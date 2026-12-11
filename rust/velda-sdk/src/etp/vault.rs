use crate::etp::http_faas::HttpCall;
use crate::etp::{
    DEFAULT_OUT_CAP, EtpClient, VERB_HTTP_DELETE, VERB_HTTP_GET, VERB_HTTP_POST, VERB_HTTP_PUT,
};

#[derive(Debug, Clone, Copy)]
pub struct Vault {
    binding_idx: u16,
    out_cap: usize,
}

impl EtpClient for Vault {
    const KIND: &'static str = "vault";

    #[inline]
    fn from_binding_idx(binding_idx: u16) -> Self {
        Self {
            binding_idx,
            out_cap: DEFAULT_OUT_CAP,
        }
    }
}

impl Vault {
    #[inline]
    pub fn with_response_cap(mut self, bytes: usize) -> Self {
        self.out_cap = bytes.max(256);
        self
    }

    pub fn get(&self, path: &str) -> HttpCall {
        HttpCall::new(self.binding_idx, VERB_HTTP_GET, path, self.out_cap)
    }

    pub fn post(&self, path: &str) -> HttpCall {
        HttpCall::new(self.binding_idx, VERB_HTTP_POST, path, self.out_cap)
    }

    pub fn put(&self, path: &str) -> HttpCall {
        HttpCall::new(self.binding_idx, VERB_HTTP_PUT, path, self.out_cap)
    }

    pub fn delete(&self, path: &str) -> HttpCall {
        HttpCall::new(self.binding_idx, VERB_HTTP_DELETE, path, self.out_cap)
    }
}
