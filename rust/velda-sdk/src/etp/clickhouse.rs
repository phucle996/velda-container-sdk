use crate::etp::{
    DEFAULT_OUT_CAP, EtpClient, EtpError, VERB_EXEC, VERB_QUERY, call_etp, check_status,
};

#[derive(Debug, Clone, Copy)]
pub struct ClickHouse {
    binding_idx: u16,
    out_cap: usize,
}

impl EtpClient for ClickHouse {
    const KIND: &'static str = "clickhouse";

    #[inline]
    fn from_binding_idx(binding_idx: u16) -> Self {
        Self {
            binding_idx,
            out_cap: DEFAULT_OUT_CAP,
        }
    }
}

impl ClickHouse {
    #[inline]
    pub fn with_response_cap(mut self, bytes: usize) -> Self {
        self.out_cap = bytes.max(256);
        self
    }

    /// Executes a ClickHouse SQL query over HTTP and returns the raw response bytes.
    pub fn query(&self, sql: &str) -> Result<Vec<u8>, EtpError> {
        let resp = call_etp(
            self.binding_idx,
            VERB_QUERY,
            0,
            &[],
            &[],
            sql.as_bytes(),
            self.out_cap,
        )?;
        if resp.status >= 200 && resp.status < 300 {
            return Ok(resp.body);
        }
        if resp.status >= 100 {
            return Err(EtpError::Backend(format!(
                "clickhouse http {}: {}",
                resp.status,
                resp.body_lossy()
            )));
        }
        check_status(&resp)?;
        Ok(resp.body)
    }

    pub fn query_json<T: serde::de::DeserializeOwned>(&self, sql: &str) -> Result<T, EtpError> {
        let bytes = self.query(sql)?;
        serde_json::from_slice(&bytes)
            .map_err(|e| EtpError::Protocol(format!("clickhouse json decode: {e}")))
    }

    pub fn exec(&self, sql: &str) -> Result<(), EtpError> {
        let resp = call_etp(
            self.binding_idx,
            VERB_EXEC,
            0,
            &[],
            &[],
            sql.as_bytes(),
            4096,
        )?;
        if resp.status >= 200 && resp.status < 300 {
            return Ok(());
        }
        if resp.status >= 100 {
            return Err(EtpError::Backend(format!(
                "clickhouse http {}: {}",
                resp.status,
                resp.body_lossy()
            )));
        }
        check_status(&resp)
    }
}
