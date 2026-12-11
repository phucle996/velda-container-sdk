use crate::etp::{
    DEFAULT_OUT_CAP, EtpClient, EtpError, STATUS_NOT_FOUND, VERB_DEL, VERB_GET, VERB_SET, call_etp,
    check_status,
};

#[derive(Debug, Clone, Copy)]
pub struct Memcached {
    binding_idx: u16,
    out_cap: usize,
}

impl EtpClient for Memcached {
    const KIND: &'static str = "memcached";

    #[inline]
    fn from_binding_idx(binding_idx: u16) -> Self {
        Self {
            binding_idx,
            out_cap: DEFAULT_OUT_CAP,
        }
    }
}

impl Memcached {
    #[inline]
    pub fn with_response_cap(mut self, bytes: usize) -> Self {
        self.out_cap = bytes.max(256);
        self
    }

    pub fn get(&self, key: &str) -> Result<Option<Vec<u8>>, EtpError> {
        let resp = call_etp(
            self.binding_idx,
            VERB_GET,
            0,
            key.as_bytes(),
            &[],
            &[],
            self.out_cap,
        )?;
        if resp.status == STATUS_NOT_FOUND {
            return Ok(None);
        }
        check_status(&resp)?;
        Ok(Some(resp.body))
    }

    pub fn get_str(&self, key: &str) -> Result<Option<String>, EtpError> {
        let Some(bytes) = self.get(key)? else {
            return Ok(None);
        };
        String::from_utf8(bytes)
            .map(Some)
            .map_err(|_| EtpError::Protocol("value is not valid utf-8".into()))
    }

    pub fn set(&self, key: &str, value: impl AsRef<[u8]>) -> Result<(), EtpError> {
        let resp = call_etp(
            self.binding_idx,
            VERB_SET,
            0,
            key.as_bytes(),
            &[],
            value.as_ref(),
            256,
        )?;
        check_status(&resp)
    }

    pub fn set_ex(
        &self,
        key: &str,
        value: impl AsRef<[u8]>,
        ttl_secs: u64,
    ) -> Result<(), EtpError> {
        let ttl = ttl_secs.to_string();
        let resp = call_etp(
            self.binding_idx,
            VERB_SET,
            0,
            key.as_bytes(),
            &[(b"ttl", ttl.as_bytes())],
            value.as_ref(),
            256,
        )?;
        check_status(&resp)
    }

    pub fn del(&self, key: &str) -> Result<bool, EtpError> {
        let resp = call_etp(self.binding_idx, VERB_DEL, 0, key.as_bytes(), &[], &[], 256)?;
        if resp.status == STATUS_NOT_FOUND {
            return Ok(false);
        }
        check_status(&resp)?;
        Ok(true)
    }
}
