use crate::etp::EtpError;

pub type Result<T> = core::result::Result<T, Error>;

#[derive(Debug, Clone)]
pub struct Error {
    status: u16,
    message: String,
}

impl Error {
    #[inline]
    pub fn new(status: u16, message: impl Into<String>) -> Self {
        Self {
            status,
            message: message.into(),
        }
    }

    #[inline]
    pub fn bad_request(msg: impl Into<String>) -> Self {
        Self::new(400, msg)
    }

    #[inline]
    pub fn unauthorized(msg: impl Into<String>) -> Self {
        Self::new(401, msg)
    }

    #[inline]
    pub fn forbidden(msg: impl Into<String>) -> Self {
        Self::new(403, msg)
    }

    #[inline]
    pub fn not_found(msg: impl Into<String>) -> Self {
        Self::new(404, msg)
    }

    #[inline]
    pub fn conflict(msg: impl Into<String>) -> Self {
        Self::new(409, msg)
    }

    #[inline]
    pub fn internal(msg: impl Into<String>) -> Self {
        Self::new(500, msg)
    }

    #[inline]
    pub fn http_status(&self) -> u16 {
        self.status
    }

    #[inline]
    pub fn message(&self) -> &str {
        &self.message
    }
}

impl core::fmt::Display for Error {
    fn fmt(&self, f: &mut core::fmt::Formatter<'_>) -> core::fmt::Result {
        write!(f, "HTTP {}: {}", self.status, self.message)
    }
}

impl From<EtpError> for Error {
    fn from(e: EtpError) -> Self {
        let status = match &e {
            EtpError::NotBound(_) | EtpError::KindMismatch { .. } => 500,
            EtpError::NotFound => 404,
            EtpError::Timeout => 504,
            EtpError::Unavailable(_) => 503,
            EtpError::InvalidRequest(_) => 400,
            EtpError::BudgetExceeded => 429,
            EtpError::Backend(_) | EtpError::Protocol(_) | EtpError::Host(_) => 502,
        };
        Self::new(status, e.to_string())
    }
}
