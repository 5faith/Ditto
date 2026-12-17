//! Encryption compatible with the existing RDitto ciphertext format.
//!
//! Ported from `core/src/crypto.cpp`: AES-256-CBC body, SHA-256 integrity
//! checks, and a 100000-round AES-ECB key transform. The wire format is byte
//! compatible with the C++ implementation so both versions can read each
//! other's encrypted payloads.

use aes::cipher::block_padding::Pkcs7;
use aes::cipher::{BlockEncrypt, KeyInit};
use aes::Aes256;
use cbc::cipher::{BlockDecryptMut, BlockEncryptMut, KeyIvInit};
use rand::RngCore;
use sha2::{Digest, Sha256};

use crate::error::{RDittoError, Result};

const SIG1: u32 = 0x139C_5AFE;
const SIG2: u32 = 0xBF35_62DA;
const KEY_ENC_ROUNDS: u32 = 100_000;

/// Packed header layout, 140 bytes:
/// header_hash[32] sig1 sig2 master_seed[16] iv[16] contents_hash[32]
/// master_seed2[32] key_enc_rounds.
const HEADER_LEN: usize = 32 + 4 + 4 + 16 + 16 + 32 + 32 + 4;

type Aes256CbcEnc = cbc::Encryptor<Aes256>;
type Aes256CbcDec = cbc::Decryptor<Aes256>;

#[derive(Debug, Clone)]
struct Header {
    header_hash: [u8; 32],
    sig1: u32,
    sig2: u32,
    master_seed: [u8; 16],
    iv: [u8; 16],
    contents_hash: [u8; 32],
    master_seed2: [u8; 32],
    key_enc_rounds: u32,
}

impl Header {
    fn parse(bytes: &[u8]) -> Header {
        let mut offset = 0usize;
        let mut header_hash = [0u8; 32];
        header_hash.copy_from_slice(&bytes[offset..offset + 32]);
        offset += 32;
        let sig1 = u32::from_le_bytes(bytes[offset..offset + 4].try_into().unwrap());
        offset += 4;
        let sig2 = u32::from_le_bytes(bytes[offset..offset + 4].try_into().unwrap());
        offset += 4;
        let mut master_seed = [0u8; 16];
        master_seed.copy_from_slice(&bytes[offset..offset + 16]);
        offset += 16;
        let mut iv = [0u8; 16];
        iv.copy_from_slice(&bytes[offset..offset + 16]);
        offset += 16;
        let mut contents_hash = [0u8; 32];
        contents_hash.copy_from_slice(&bytes[offset..offset + 32]);
        offset += 32;
        let mut master_seed2 = [0u8; 32];
        master_seed2.copy_from_slice(&bytes[offset..offset + 32]);
        offset += 32;
        let key_enc_rounds = u32::from_le_bytes(bytes[offset..offset + 4].try_into().unwrap());
        Header {
            header_hash,
            sig1,
            sig2,
            master_seed,
            iv,
            contents_hash,
            master_seed2,
            key_enc_rounds,
        }
    }

    fn to_bytes(&self) -> Vec<u8> {
        let mut out = Vec::with_capacity(HEADER_LEN);
        out.extend_from_slice(&self.header_hash);
        out.extend_from_slice(&self.sig1.to_le_bytes());
        out.extend_from_slice(&self.sig2.to_le_bytes());
        out.extend_from_slice(&self.master_seed);
        out.extend_from_slice(&self.iv);
        out.extend_from_slice(&self.contents_hash);
        out.extend_from_slice(&self.master_seed2);
        out.extend_from_slice(&self.key_enc_rounds.to_le_bytes());
        out
    }
}

fn sha256(data: &[u8]) -> [u8; 32] {
    let mut hasher = Sha256::new();
    hasher.update(data);
    hasher.finalize().into()
}

fn fill_random(buffer: &mut [u8]) {
    rand::rngs::OsRng.fill_bytes(buffer);
}

/// Encrypts the full 32-byte key buffer as two AES-256 ECB blocks per round.
fn transform_master_key(master_key: &[u8; 32], seed: &[u8; 32], rounds: u32) -> Result<[u8; 32]> {
    let cipher = Aes256::new_from_slice(seed)
        .map_err(|_| RDittoError::message("Crypto: failed to transform master key"))?;
    let mut key_copy = *master_key;
    for _ in 0..rounds {
        for chunk in key_copy.chunks_mut(16) {
            let block = aes::cipher::generic_array::GenericArray::from_mut_slice(chunk);
            cipher.encrypt_block(block);
        }
    }

    // Same known-answer check the legacy implementation performs.
    const REFERENCE: [u8; 16] = [
        0x8e, 0xa2, 0xb7, 0xca, 0x51, 0x67, 0x45, 0xbf, 0xea, 0xfc, 0x49, 0x90, 0x4b, 0x49, 0x60,
        0x89,
    ];
    let test_key: [u8; 32] = std::array::from_fn(|i| i as u8);
    let check_cipher = Aes256::new_from_slice(&test_key)
        .map_err(|_| RDittoError::message("Crypto: failed to transform master key"))?;
    let mut test_block: [u8; 16] = std::array::from_fn(|i| ((i as u8) << 4) | i as u8);
    let block = aes::cipher::generic_array::GenericArray::from_mut_slice(&mut test_block);
    check_cipher.encrypt_block(block);
    if test_block != REFERENCE {
        return Err(RDittoError::message(
            "Crypto: failed to transform master key",
        ));
    }

    Ok(sha256(&key_copy))
}

fn derive_final_key(header: &Header, master_key: &[u8; 32]) -> Result<[u8; 32]> {
    let transformed =
        transform_master_key(master_key, &header.master_seed2, header.key_enc_rounds)?;
    let mut hasher = Sha256::new();
    hasher.update(header.master_seed);
    hasher.update(transformed);
    Ok(hasher.finalize().into())
}

fn to_hex(data: &[u8]) -> String {
    let mut out = String::with_capacity(data.len() * 2);
    for byte in data {
        out.push_str(&format!("{byte:02x}"));
    }
    out
}

pub struct Crypto;

impl Crypto {
    pub fn encrypt(plain: &[u8], password: &str) -> Result<Vec<u8>> {
        if plain.is_empty() {
            return Err(RDittoError::message("Crypto: input is empty"));
        }
        if password.is_empty() {
            return Err(RDittoError::message("Crypto: password is empty"));
        }

        let mut header = Header {
            header_hash: [0u8; 32],
            sig1: SIG1,
            sig2: SIG2,
            master_seed: [0u8; 16],
            iv: [0u8; 16],
            contents_hash: [0u8; 32],
            master_seed2: [0u8; 32],
            key_enc_rounds: KEY_ENC_ROUNDS,
        };
        fill_random(&mut header.master_seed);
        fill_random(&mut header.iv);
        fill_random(&mut header.master_seed2);

        let master_key = sha256(password.as_bytes());
        let final_key = derive_final_key(&header, &master_key)?;

        header.contents_hash = sha256(plain);

        let mut body = header.to_bytes();
        let hash = sha256(&body[32..]);
        body[..32].copy_from_slice(&hash);
        header.header_hash = hash;

        let encryptor = Aes256CbcEnc::new_from_slices(&final_key, &header.iv)
            .map_err(|_| RDittoError::message("Crypto: failed to initialize AES"))?;
        let ciphertext = encryptor.encrypt_padded_vec_mut::<Pkcs7>(plain);

        let mut output = body;
        output.extend_from_slice(&ciphertext);
        Ok(output)
    }

    pub fn decrypt(cipher: &[u8], password: &str) -> Result<Vec<u8>> {
        if cipher.len() < HEADER_LEN {
            return Err(RDittoError::message("Crypto: ciphertext too short"));
        }
        if password.is_empty() {
            return Err(RDittoError::message("Crypto: password is empty"));
        }

        let header = Header::parse(cipher);
        let header_check = sha256(&cipher[32..HEADER_LEN]);
        if header_check != header.header_hash {
            return Err(RDittoError::message(
                "Crypto: header integrity check failed",
            ));
        }
        if header.sig1 != SIG1 || header.sig2 != SIG2 {
            return Err(RDittoError::message("Crypto: invalid signature"));
        }

        let master_key = sha256(password.as_bytes());
        let final_key = derive_final_key(&header, &master_key)?;

        let encrypted = &cipher[HEADER_LEN..];
        if encrypted.is_empty() || encrypted.len() % 16 != 0 {
            return Err(RDittoError::message("Crypto: invalid ciphertext length"));
        }
        let decryptor = Aes256CbcDec::new_from_slices(&final_key, &header.iv)
            .map_err(|_| RDittoError::message("Crypto: failed to initialize AES"))?;
        let plain = decryptor
            .decrypt_padded_vec_mut::<Pkcs7>(encrypted)
            .map_err(|_| RDittoError::message("Crypto: decryption failed"))?;

        if sha256(&plain) != header.contents_hash {
            return Err(RDittoError::message(
                "Crypto: content integrity check failed",
            ));
        }
        Ok(plain)
    }

    pub fn sha256(data: &[u8]) -> [u8; 32] {
        sha256(data)
    }

    pub fn sha256_hex(data: &[u8]) -> String {
        to_hex(&sha256(data))
    }

    pub fn sha256_hex_str(text: &str) -> String {
        Self::sha256_hex(text.as_bytes())
    }

    pub fn random_hex(byte_count: usize) -> String {
        let mut bytes = vec![0u8; byte_count];
        fill_random(&mut bytes);
        to_hex(&bytes)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn roundtrip_and_integrity() {
        let message = "RDitto secret message 你好";
        let plain = message.as_bytes().to_vec();
        let password = "correct horse battery staple";

        let cipher = Crypto::encrypt(&plain, password).unwrap();
        assert!(cipher.len() > plain.len());
        assert_eq!(Crypto::decrypt(&cipher, password).unwrap(), plain);

        assert!(Crypto::decrypt(&cipher, "wrong password").is_err());

        let mut tampered = cipher.clone();
        let last = tampered.len() - 1;
        tampered[last] ^= 0xFF;
        assert!(Crypto::decrypt(&tampered, password).is_err());

        assert_eq!(
            Crypto::sha256_hex_str("abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
        );
        assert_eq!(Crypto::random_hex(8).len(), 16);
    }

    #[test]
    fn aes256_known_answer() {
        let key: [u8; 32] = std::array::from_fn(|i| i as u8);
        let mut block: [u8; 16] = std::array::from_fn(|i| ((i as u8) << 4) | i as u8);
        let cipher = Aes256::new_from_slice(&key).unwrap();
        cipher.encrypt_block(aes::cipher::generic_array::GenericArray::from_mut_slice(
            &mut block,
        ));
        assert_eq!(
            block,
            [
                0x8e, 0xa2, 0xb7, 0xca, 0x51, 0x67, 0x45, 0xbf, 0xea, 0xfc, 0x49, 0x90, 0x4b, 0x49,
                0x60, 0x89
            ]
        );
    }

    #[test]
    fn header_length_is_stable() {
        assert_eq!(HEADER_LEN, 140);
        let cipher = Crypto::encrypt(b"x", "pw").unwrap();
        assert_eq!(&cipher[..32].len(), &32);
        assert!(cipher.len() > HEADER_LEN);
    }
}
