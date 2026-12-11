pub mod clickhouse;
pub mod http_faas;
pub mod memcached;
pub mod nats;
pub mod postgres;
pub mod redis;
pub mod vault;

use crate::abi::{active_ctx, host_etp_call, lookup_baked_etp, ptr_slice};

pub(crate) const DEFAULT_OUT_CAP: usize = 65_536;

pub(crate) const VERB_GET: u16 = 1;
pub(crate) const VERB_SET: u16 = 2;
pub(crate) const VERB_DEL: u16 = 3;
pub(crate) const VERB_INCR: u16 = 4;
pub(crate) const VERB_EXPIRE: u16 = 5;
pub(crate) const VERB_HGET: u16 = 6;
pub(crate) const VERB_HSET: u16 = 7;

pub(crate) const VERB_QUERY: u16 = 10;
pub(crate) const VERB_EXEC: u16 = 11;

pub(crate) const VERB_PUBLISH: u16 = 31;

pub(crate) const VERB_INVOKE: u16 = 40;
pub(crate) const VERB_HTTP_GET: u16 = 41;
pub(crate) const VERB_HTTP_POST: u16 = 42;
pub(crate) const VERB_HTTP_PUT: u16 = 43;
pub(crate) const VERB_HTTP_DELETE: u16 = 44;
pub(crate) const VERB_HTTP_PATCH: u16 = 45;

pub(crate) const VERB_RAW: u16 = 255;

pub(crate) const STATUS_OK: u16 = 0;
pub(crate) const STATUS_NOT_FOUND: u16 = 1;
pub(crate) const STATUS_INVALID_REQUEST: u16 = 2;
pub(crate) const STATUS_PERMISSION_DENIED: u16 = 3;
pub(crate) const STATUS_TIMEOUT: u16 = 4;
pub(crate) const STATUS_BACKEND_ERROR: u16 = 5;
pub(crate) const STATUS_UNAVAILABLE: u16 = 6;

const HOST_ERR_INVALID_BINDING: i32 = -1;
const HOST_ERR_DISABLED: i32 = -2;
const HOST_ERR_INVALID_MEMORY: i32 = -3;
const HOST_ERR_MALFORMED_REQUEST: i32 = -4;
const HOST_ERR_OUTPUT_TOO_SMALL: i32 = -5;
const HOST_ERR_BUDGET_EXCEEDED: i32 = -6;

const REQ_HEADER_LEN: usize = 16;
const RESP_HEADER_LEN: usize = 12;
const MAX_META_ENTRIES: usize = 256;

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum EtpError {
    NotBound(String),
    KindMismatch {
        etp_id: String,
        expected: &'static str,
        actual: String,
    },
    NotFound,
    Timeout,
    Unavailable(String),
    InvalidRequest(String),
    BudgetExceeded,
    Backend(String),
    Protocol(String),
    Host(String),
}

impl core::fmt::Display for EtpError {
    fn fmt(&self, f: &mut core::fmt::Formatter<'_>) -> core::fmt::Result {
        match self {
            Self::NotBound(id) => write!(f, "etp '{id}' is not bound to this container"),
            Self::KindMismatch {
                etp_id,
                expected,
                actual,
            } => write!(
                f,
                "etp '{etp_id}' has kind '{actual}', expected '{expected}'"
            ),
            Self::NotFound => f.write_str("etp resource not found"),
            Self::Timeout => f.write_str("etp call timed out"),
            Self::Unavailable(m) => write!(f, "etp unavailable: {m}"),
            Self::InvalidRequest(m) => write!(f, "invalid etp request: {m}"),
            Self::BudgetExceeded => f.write_str("etp call budget exceeded (max 64 per request)"),
            Self::Backend(m) => write!(f, "etp backend error: {m}"),
            Self::Protocol(m) => write!(f, "etp protocol error: {m}"),
            Self::Host(m) => write!(f, "etp host error: {m}"),
        }
    }
}

impl std::error::Error for EtpError {}

pub trait EtpClient: Sized {
    const KIND: &'static str;
    fn from_binding_idx(binding_idx: u16) -> Self;
}

/// Resolves a bound ETP handle from the container's read-only `BakedEtpTable` (~1 ns, 0 hostcalls).
/// Fails fast if `etp_id` is not bound to this container or has a different `EtpKind`.
pub fn connect<T: EtpClient>(etp_id: &str) -> Result<T, EtpError> {
    let ctx = active_ctx().ok_or_else(|| EtpError::Host("no active container context".into()))?;
    // SAFETY: Host baked read-only `BakedEtpTable` at `[etp_buf_ptr..etp_buf_ptr+etp_buf_len)`.
    let raw = unsafe { ptr_slice(ctx.etp_buf_ptr, ctx.etp_buf_len) };
    let Some((binding_idx, actual_kind)) = lookup_baked_etp(raw, etp_id) else {
        return Err(EtpError::NotBound(etp_id.to_string()));
    };
    if actual_kind != T::KIND {
        return Err(EtpError::KindMismatch {
            etp_id: etp_id.to_string(),
            expected: T::KIND,
            actual: actual_kind.to_string(),
        });
    }
    Ok(T::from_binding_idx(binding_idx))
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) struct RawResponse {
    pub status: u16,
    pub flags: u16,
    pub meta: Vec<(Vec<u8>, Vec<u8>)>,
    pub body: Vec<u8>,
}

impl RawResponse {
    pub fn meta_str(&self, key: &str) -> Option<&str> {
        let kb = key.as_bytes();
        self.meta
            .iter()
            .find(|(k, _)| k.eq_ignore_ascii_case(kb))
            .and_then(|(_, v)| core::str::from_utf8(v).ok())
    }

    pub fn body_lossy(&self) -> String {
        String::from_utf8_lossy(&self.body).into_owned()
    }
}

pub(crate) fn encode_request(
    verb: u16,
    flags: u16,
    target: &[u8],
    meta: &[(&[u8], &[u8])],
    body: &[u8],
) -> Vec<u8> {
    let meta_bytes: usize = meta.iter().map(|(k, v)| 6 + k.len() + v.len()).sum();
    let mut out = Vec::with_capacity(REQ_HEADER_LEN + target.len() + meta_bytes + body.len());
    out.extend_from_slice(&verb.to_le_bytes());
    out.extend_from_slice(&flags.to_le_bytes());
    out.extend_from_slice(&(target.len() as u32).to_le_bytes());
    out.extend_from_slice(&(meta.len() as u32).to_le_bytes());
    out.extend_from_slice(&(body.len() as u32).to_le_bytes());
    out.extend_from_slice(target);
    for &(k, v) in meta {
        out.extend_from_slice(&(k.len() as u16).to_le_bytes());
        out.extend_from_slice(&(v.len() as u32).to_le_bytes());
        out.extend_from_slice(k);
        out.extend_from_slice(v);
    }
    out.extend_from_slice(body);
    out
}

pub(crate) fn decode_response(buf: &[u8]) -> Result<RawResponse, EtpError> {
    if buf.len() < RESP_HEADER_LEN {
        return Err(EtpError::Protocol("response envelope truncated".into()));
    }
    let status = u16::from_le_bytes([buf[0], buf[1]]);
    let flags = u16::from_le_bytes([buf[2], buf[3]]);
    let meta_count = u32::from_le_bytes([buf[4], buf[5], buf[6], buf[7]]) as usize;
    let body_len = u32::from_le_bytes([buf[8], buf[9], buf[10], buf[11]]) as usize;
    if meta_count > MAX_META_ENTRIES {
        return Err(EtpError::Protocol(
            "response meta count exceeds limit".into(),
        ));
    }
    let mut cur = RESP_HEADER_LEN;
    let mut meta = Vec::with_capacity(meta_count);
    for _ in 0..meta_count {
        if cur + 6 > buf.len() {
            return Err(EtpError::Protocol("response meta header truncated".into()));
        }
        let klen = u16::from_le_bytes([buf[cur], buf[cur + 1]]) as usize;
        let vlen =
            u32::from_le_bytes([buf[cur + 2], buf[cur + 3], buf[cur + 4], buf[cur + 5]]) as usize;
        cur += 6;
        let kend = cur
            .checked_add(klen)
            .ok_or_else(|| EtpError::Protocol("meta key overflow".into()))?;
        let vend = kend
            .checked_add(vlen)
            .ok_or_else(|| EtpError::Protocol("meta val overflow".into()))?;
        if vend > buf.len() {
            return Err(EtpError::Protocol("response meta payload truncated".into()));
        }
        meta.push((buf[cur..kend].to_vec(), buf[kend..vend].to_vec()));
        cur = vend;
    }

    let body_end = cur
        .checked_add(body_len)
        .ok_or_else(|| EtpError::Protocol("body length overflow".into()))?;
    if body_end > buf.len() {
        return Err(EtpError::Protocol("response body truncated".into()));
    }
    Ok(RawResponse {
        status,
        flags,
        meta,
        body: buf[cur..body_end].to_vec(),
    })
}

pub(crate) fn call_etp(
    binding_idx: u16,
    verb: u16,
    flags: u16,
    target: &[u8],
    meta: &[(&[u8], &[u8])],
    body: &[u8],
    out_cap: usize,
) -> Result<RawResponse, EtpError> {
    let req_bytes = encode_request(verb, flags, target, meta, body);
    let mut out_buf = vec![0u8; out_cap.max(256)];
    // SAFETY: `req_bytes` and `out_buf` are valid contiguous allocations in guest linear memory.
    let rc = unsafe {
        host_etp_call(
            binding_idx as i32,
            req_bytes.as_ptr() as i32,
            req_bytes.len() as i32,
            out_buf.as_mut_ptr() as i32,
            out_buf.len() as i32,
        )
    };
    if rc < 0 {
        return Err(match rc {
            HOST_ERR_INVALID_BINDING => EtpError::Host("invalid etp binding index".into()),
            HOST_ERR_DISABLED => EtpError::Host("etp calls disabled in this runtime".into()),
            HOST_ERR_INVALID_MEMORY => EtpError::Host("invalid guest memory span".into()),
            HOST_ERR_MALFORMED_REQUEST => {
                EtpError::InvalidRequest("malformed request envelope".into())
            }
            HOST_ERR_OUTPUT_TOO_SMALL => {
                EtpError::Host("etp response exceeded guest output buffer capacity".into())
            }
            HOST_ERR_BUDGET_EXCEEDED => EtpError::BudgetExceeded,
            other => EtpError::Host(format!("etp hostcall failed with code {other}")),
        });
    }
    let written = rc as usize;
    if written > out_buf.len() {
        return Err(EtpError::Protocol(
            "host reported length beyond output buffer".into(),
        ));
    }
    decode_response(&out_buf[..written])
}

pub(crate) fn check_status(resp: &RawResponse) -> Result<(), EtpError> {
    match resp.status {
        STATUS_OK => Ok(()),
        STATUS_NOT_FOUND => Err(EtpError::NotFound),
        STATUS_INVALID_REQUEST => Err(EtpError::InvalidRequest(resp.body_lossy())),
        STATUS_PERMISSION_DENIED => Err(EtpError::Backend(format!(
            "permission denied: {}",
            resp.body_lossy()
        ))),
        STATUS_TIMEOUT => Err(EtpError::Timeout),
        STATUS_BACKEND_ERROR => Err(EtpError::Backend(resp.body_lossy())),
        STATUS_UNAVAILABLE => Err(EtpError::Unavailable(resp.body_lossy())),
        other => Err(EtpError::Backend(format!(
            "status {other}: {}",
            resp.body_lossy()
        ))),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn envelope_encode_decode() {
        let req = encode_request(VERB_SET, 0, b"user:1", &[(b"ttl", b"60")], b"ok");
        assert_eq!(u16::from_le_bytes([req[0], req[1]]), VERB_SET);
        assert_eq!(u32::from_le_bytes([req[4], req[5], req[6], req[7]]), 6);
        assert_eq!(u32::from_le_bytes([req[8], req[9], req[10], req[11]]), 1);
        assert_eq!(u32::from_le_bytes([req[12], req[13], req[14], req[15]]), 2);

        let mut resp_raw = Vec::new();
        resp_raw.extend_from_slice(&STATUS_OK.to_le_bytes());
        resp_raw.extend_from_slice(&0u16.to_le_bytes());
        resp_raw.extend_from_slice(&1u32.to_le_bytes());
        resp_raw.extend_from_slice(&4u32.to_le_bytes());
        resp_raw.extend_from_slice(&3u16.to_le_bytes());
        resp_raw.extend_from_slice(&2u32.to_le_bytes());
        resp_raw.extend_from_slice(b"tag");
        resp_raw.extend_from_slice(b"ok");
        resp_raw.extend_from_slice(b"body");

        let decoded = decode_response(&resp_raw).unwrap();
        assert_eq!(decoded.status, STATUS_OK);
        assert_eq!(decoded.meta_str("tag"), Some("ok"));
        assert_eq!(decoded.body, b"body");
    }
}
