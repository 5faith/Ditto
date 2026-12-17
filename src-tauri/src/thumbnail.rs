//! Turns stored clipboard image formats into data URLs the web view can render.
//!
//! Only formats the browser decodes natively are produced: PNG is passed
//! through, and raw `CF_DIB` / `CF_DIBV5` payloads get a `BITMAPFILEHEADER` so
//! they become a regular BMP image. Everything else (TIFF, metafiles) returns
//! `None` and the UI just falls back to the text preview.

use rditto_core::clip_format::{FORMAT_DIB, FORMAT_PNG};
use rditto_core::ClipFormat;

/// Payloads above this size are skipped: base64 in a data URL would bloat every
/// list refresh far more than a thumbnail is worth.
pub const DEFAULT_MAX_BYTES: usize = 1_500_000;

const FORMAT_DIBV5: &str = "CF_DIBV5";
const BM_HEADER_SIZE: usize = 14;

pub fn data_url(formats: &[ClipFormat], max_bytes: usize) -> Option<String> {
    // PNG first (lossless, browser native), then the raw DIB variants.
    let mut candidates: Vec<&ClipFormat> = formats
        .iter()
        .filter(|format| {
            format.name.eq_ignore_ascii_case(FORMAT_PNG)
                || format.name.eq_ignore_ascii_case("image/png")
        })
        .collect();
    candidates.extend(formats.iter().filter(|format| {
        format.name.eq_ignore_ascii_case(FORMAT_DIBV5)
            || format.name.eq_ignore_ascii_case(FORMAT_DIB)
            || format.name.eq_ignore_ascii_case("image/bmp")
    }));

    for format in candidates {
        if format.data.is_empty() || format.data.len() > max_bytes {
            continue;
        }
        if format.name.eq_ignore_ascii_case(FORMAT_PNG)
            || format.name.eq_ignore_ascii_case("image/png")
        {
            return Some(format!("data:image/png;base64,{}", base64(&format.data)));
        }
        if let Some(bmp) = dib_to_bmp(&format.data) {
            return Some(format!("data:image/bmp;base64,{}", base64(&bmp)));
        }
    }
    None
}

fn u32_at(data: &[u8], offset: usize) -> Option<u32> {
    data.get(offset..offset + 4)
        .and_then(|slice| slice.try_into().ok())
        .map(u32::from_le_bytes)
}

fn u16_at(data: &[u8], offset: usize) -> Option<u16> {
    data.get(offset..offset + 2)
        .and_then(|slice| slice.try_into().ok())
        .map(u16::from_le_bytes)
}

/// Wraps a device independent bitmap (the payload stored for `CF_DIB`) into a
/// `.bmp` file: 14 byte file header plus a `BITMAPINFO` block.
///
/// 24/32 bpp payloads are re-emitted with a plain 40 byte `BITMAPINFOHEADER`
/// and `BI_RGB`; WebView2 renders that reliably, while `BITMAPV4/V5` headers
/// with inline colour masks are hit and miss. Lower bit depths keep their
/// palette and are wrapped untouched.
fn dib_to_bmp(dib: &[u8]) -> Option<Vec<u8>> {
    let header_size = u32_at(dib, 0)? as usize;
    if header_size < 40 || dib.len() <= header_size {
        return None;
    }
    let width = u32_at(dib, 4)?;
    let height = u32_at(dib, 8)?;
    let bit_count = u16_at(dib, 14)? as usize;
    let compression = u32_at(dib, 16)? as usize;
    let size_image = u32_at(dib, 20)?;
    let colors_used = u32_at(dib, 32).unwrap_or(0) as usize;

    // Colour table (or the three inline bit masks of BI_BITFIELDS) sits between
    // the header and the pixel data.
    let extra = if compression == 3 && header_size == 40 {
        12
    } else if bit_count <= 8 {
        let entries = if colors_used > 0 {
            colors_used
        } else {
            1usize << bit_count
        };
        entries * 4
    } else {
        0
    };
    let pixel_offset = header_size + extra;
    if pixel_offset > dib.len() {
        return None;
    }
    let pixels = &dib[pixel_offset..];

    let info = if bit_count == 24 || bit_count == 32 {
        let mut header = vec![0u8; 40];
        header[0..4].copy_from_slice(&40u32.to_le_bytes());
        header[4..8].copy_from_slice(&width.to_le_bytes());
        header[8..12].copy_from_slice(&height.to_le_bytes());
        header[12..14].copy_from_slice(&1u16.to_le_bytes());
        header[14..16].copy_from_slice(&(bit_count as u16).to_le_bytes());
        // compression = BI_RGB, colours = 0
        header[20..24].copy_from_slice(&size_image.to_le_bytes());
        header
    } else {
        dib[..pixel_offset].to_vec()
    };

    let offset = BM_HEADER_SIZE + info.len();
    let file_size = offset + pixels.len();
    let mut bmp = Vec::with_capacity(file_size);
    bmp.extend_from_slice(b"BM");
    bmp.extend_from_slice(&(file_size as u32).to_le_bytes());
    bmp.extend_from_slice(&0u32.to_le_bytes());
    bmp.extend_from_slice(&(offset as u32).to_le_bytes());
    bmp.extend_from_slice(&info);
    bmp.extend_from_slice(pixels);
    Some(bmp)
}

const BASE64_ALPHABET: &[u8; 64] =
    b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

fn base64(data: &[u8]) -> String {
    let mut out = String::with_capacity(data.len().div_ceil(3) * 4);
    for chunk in data.chunks(3) {
        let b0 = chunk[0] as u32;
        let b1 = chunk.get(1).copied().unwrap_or(0) as u32;
        let b2 = chunk.get(2).copied().unwrap_or(0) as u32;
        let triple = (b0 << 16) | (b1 << 8) | b2;
        out.push(BASE64_ALPHABET[(triple >> 18) as usize & 0x3F] as char);
        out.push(BASE64_ALPHABET[(triple >> 12) as usize & 0x3F] as char);
        out.push(if chunk.len() > 1 {
            BASE64_ALPHABET[(triple >> 6) as usize & 0x3F] as char
        } else {
            '='
        });
        out.push(if chunk.len() > 2 {
            BASE64_ALPHABET[triple as usize & 0x3F] as char
        } else {
            '='
        });
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn format(name: &str, data: Vec<u8>) -> ClipFormat {
        ClipFormat {
            name: name.to_string(),
            data,
        }
    }

    #[test]
    fn png_becomes_data_url() {
        let formats = vec![format(FORMAT_PNG, vec![0x89, b'P', b'N', b'G'])];
        let url = data_url(&formats, DEFAULT_MAX_BYTES).unwrap();
        assert!(url.starts_with("data:image/png;base64,"));
    }

    #[test]
    fn oversized_payload_is_skipped() {
        let formats = vec![format(FORMAT_PNG, vec![0u8; 64])];
        assert!(data_url(&formats, 16).is_none());
    }

    #[test]
    fn dib_is_wrapped_into_bmp() {
        let mut dib = vec![0u8; 40 + 4 * 2];
        dib[0..4].copy_from_slice(&40u32.to_le_bytes()); // header size
        dib[14..16].copy_from_slice(&24u16.to_le_bytes()); // bit count
        dib[34..38].copy_from_slice(&8u32.to_le_bytes()); // pixel data size
        let bmp = dib_to_bmp(&dib).unwrap();
        assert_eq!(&bmp[0..2], b"BM");
        assert_eq!(u32_at(&bmp, 10).unwrap() as usize, BM_HEADER_SIZE + 40);
        assert_eq!(bmp.len(), BM_HEADER_SIZE + dib.len());
    }

    #[test]
    fn v5_bitfields_dib_is_normalized_to_bi_rgb() {
        // 124 byte BITMAPV5HEADER, 32 bpp, BI_BITFIELDS, inline masks.
        let mut dib = vec![0u8; 124 + 16];
        dib[0..4].copy_from_slice(&124u32.to_le_bytes());
        dib[4..8].copy_from_slice(&8u32.to_le_bytes()); // width
        dib[8..12].copy_from_slice(&4u32.to_le_bytes()); // height
        dib[14..16].copy_from_slice(&32u16.to_le_bytes());
        dib[16..20].copy_from_slice(&3u32.to_le_bytes()); // BI_BITFIELDS
        let bmp = dib_to_bmp(&dib).unwrap();
        assert_eq!(u32_at(&bmp, 10).unwrap(), 54); // 14 + 40 byte header
        assert_eq!(bmp.len(), 14 + 40 + 16);
        assert_eq!(u32_at(&bmp, 30).unwrap(), 0); // BI_RGB in the new header
    }

    #[test]
    fn base64_matches_known_values() {
        assert_eq!(base64(b""), "");
        assert_eq!(base64(b"M"), "TQ==");
        assert_eq!(base64(b"Ma"), "TWE=");
        assert_eq!(base64(b"Man"), "TWFu");
    }
}
