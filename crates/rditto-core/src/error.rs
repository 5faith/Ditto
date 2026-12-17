use thiserror::Error;

/// Error type shared by every core module.
#[derive(Debug, Error)]
pub enum RDittoError {
    #[error("{0}")]
    Message(String),

    #[error("SQL error: {0}")]
    Sql(String),

    #[error("I/O error: {0}")]
    Io(#[from] std::io::Error),

    #[error("Invalid search pattern: {0}")]
    InvalidPattern(String),
}

pub type Result<T> = std::result::Result<T, RDittoError>;

impl RDittoError {
    pub fn message(text: impl Into<String>) -> Self {
        RDittoError::Message(text.into())
    }
}

impl From<rusqlite::Error> for RDittoError {
    fn from(error: rusqlite::Error) -> Self {
        RDittoError::Sql(error.to_string())
    }
}
