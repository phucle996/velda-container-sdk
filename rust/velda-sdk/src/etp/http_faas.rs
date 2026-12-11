use crate::etp::{
    DEFAULT_OUT_CAP, EtpClient, EtpError, VERB_HTTP_DELETE, VERB_HTTP_GET, VERB_HTTP_PATCH,
    VERB_HTTP_POST, VERB_HTTP_PUT, VERB_INVOKE, call_etp, check_status,
};

#[derive(Debug, Clone, Copy)]
pub struct HttpFaas {
    binding_idx: u16,
    out_cap: usize,
}

impl EtpClient for HttpFaas {
    const KIND: &'static str = "http_faas";

    #[inline]
    fn from_binding_idx(binding_idx: u16) -> Self {
        Self {
            binding_idx,
            out_cap: DEFAULT_OUT_CAP,
        }
    }
}

impl HttpFaas {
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

    pub fn patch(&self, path: &str) -> HttpCall {
        HttpCall::new(self.binding_idx, VERB_HTTP_PATCH, path, self.out_cap)
    }

    pub fn invoke(&self, function_path: &str) -> HttpCall {
        HttpCall::new(self.binding_idx, VERB_INVOKE, function_path, self.out_cap)
    }
}

#[derive(Debug, Clone)]
pub struct HttpCall {
    binding_idx: u16,
    verb: u16,
    path: String,
    headers: Vec<(String, String)>,
    body: Vec<u8>,
    out_cap: usize,
}

impl HttpCall {
    pub(crate) fn new(binding_idx: u16, verb: u16, path: &str, out_cap: usize) -> Self {
        Self {
            binding_idx,
            verb,
            path: path.to_string(),
            headers: Vec::new(),
            body: Vec::new(),
            out_cap,
        }
    }

    pub fn header(mut self, name: impl Into<String>, value: impl Into<String>) -> Self {
        self.headers.push((name.into(), value.into()));
        self
    }

    pub fn body(mut self, bytes: impl Into<Vec<u8>>) -> Self {
        self.body = bytes.into();
        self
    }

    pub fn json<T: serde::Serialize>(mut self, value: &T) -> Result<Self, EtpError> {
        self.body = serde_json::to_vec(value)
            .map_err(|e| EtpError::InvalidRequest(format!("json encode: {e}")))?;
        self.headers
            .push(("content-type".into(), "application/json".into()));
        Ok(self)
    }

    pub fn response_cap(mut self, bytes: usize) -> Self {
        self.out_cap = bytes.max(256);
        self
    }

    pub fn send(self) -> Result<HttpReply, EtpError> {
        let meta: Vec<(&[u8], &[u8])> = self
            .headers
            .iter()
            .map(|(k, v)| (k.as_bytes(), v.as_bytes()))
            .collect();
        let resp = call_etp(
            self.binding_idx,
            self.verb,
            0,
            self.path.as_bytes(),
            &meta,
            &self.body,
            self.out_cap,
        )?;
        // QUIRK: `velda-etp` returns HTTP status codes (>= 100) directly in `resp.status`,
        // whereas transport/pool failures use small ETP_STATUS_* codes (1..6).
        if resp.status < 100 {
            check_status(&resp)?;
        }
        let headers = resp
            .meta
            .into_iter()
            .map(|(k, v)| {
                (
                    String::from_utf8_lossy(&k).into_owned(),
                    String::from_utf8_lossy(&v).into_owned(),
                )
            })
            .collect();
        Ok(HttpReply {
            status: resp.status,
            headers,
            body: resp.body,
        })
    }
}

#[derive(Debug, Clone)]
pub struct HttpReply {
    pub status: u16,
    pub headers: Vec<(String, String)>,
    pub body: Vec<u8>,
}

impl HttpReply {
    #[inline]
    pub fn is_success(&self) -> bool {
        (200..300).contains(&self.status)
    }

    pub fn header(&self, name: &str) -> Option<&str> {
        self.headers
            .iter()
            .find(|(k, _)| k.eq_ignore_ascii_case(name))
            .map(|(_, v)| v.as_str())
    }

    pub fn text(&self) -> Result<&str, EtpError> {
        core::str::from_utf8(&self.body)
            .map_err(|_| EtpError::Protocol("http reply body is not valid utf-8".into()))
    }

    pub fn json<T: serde::de::DeserializeOwned>(&self) -> Result<T, EtpError> {
        serde_json::from_slice(&self.body)
            .map_err(|e| EtpError::Protocol(format!("http reply json decode: {e}")))
    }
}
