//! QR code generation for the viewer tool.

use qrcode::{EcLevel, QrCode};
use serde::{Deserialize, Serialize};

use crate::error::{RDittoError, Result};

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct QrMatrix {
    pub size: i32,
    pub modules: Vec<bool>,
}

impl QrMatrix {
    pub fn at(&self, x: i32, y: i32) -> bool {
        if x < 0 || y < 0 || x >= self.size || y >= self.size {
            return false;
        }
        self.modules[(y * self.size + x) as usize]
    }
}

pub fn generate_qr_code(text: &str) -> Result<QrMatrix> {
    if text.is_empty() {
        return Err(RDittoError::message("QR code requires non-empty text"));
    }
    let code = QrCode::with_error_correction_level(text.as_bytes(), EcLevel::M)
        .map_err(|_| RDittoError::message("Failed to encode QR code"))?;
    let width = code.width() as i32;
    let modules = code
        .to_colors()
        .into_iter()
        .map(|color| color == qrcode::Color::Dark)
        .collect();
    Ok(QrMatrix {
        size: width,
        modules,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn qr_code_generation() {
        let matrix = generate_qr_code("RDitto clipboard").unwrap();
        assert!(matrix.size >= 21);
        assert_eq!(matrix.modules.len(), (matrix.size * matrix.size) as usize);
        // Top-left finder pattern: 7x7 dark border, white ring, 3x3 dark center.
        assert!(matrix.at(0, 0));
        assert!(matrix.at(6, 0));
        assert!(matrix.at(0, 6));
        assert!(!matrix.at(1, 1));
        assert!(matrix.at(3, 3));
        assert!(generate_qr_code("").is_err());
    }
}
