use crate::etp::{
    DEFAULT_OUT_CAP, EtpClient, EtpError, STATUS_NOT_FOUND, VERB_DEL, VERB_EXPIRE, VERB_GET,
    VERB_HGET, VERB_HSET, VERB_INCR, VERB_RAW, VERB_SET, call_etp, check_status,
};

fn resp2_get(binding_idx: u16, out_cap: usize, key: &str) -> Result<Option<Vec<u8>>, EtpError> {
    let resp = call_etp(binding_idx, VERB_GET, 0, key.as_bytes(), &[], &[], out_cap)?;
    if resp.status == STATUS_NOT_FOUND {
        return Ok(None);
    }
    check_status(&resp)?;
    Ok(Some(resp.body))
}

fn resp2_get_str(binding_idx: u16, out_cap: usize, key: &str) -> Result<Option<String>, EtpError> {
    let Some(bytes) = resp2_get(binding_idx, out_cap, key)? else {
        return Ok(None);
    };
    String::from_utf8(bytes)
        .map(Some)
        .map_err(|_| EtpError::Protocol("value is not valid utf-8".into()))
}

fn resp2_set(binding_idx: u16, key: &str, value: &[u8]) -> Result<(), EtpError> {
    let resp = call_etp(binding_idx, VERB_SET, 0, key.as_bytes(), &[], value, 256)?;
    check_status(&resp)
}

fn resp2_set_ex(binding_idx: u16, key: &str, value: &[u8], ttl_secs: u64) -> Result<(), EtpError> {
    let ttl = ttl_secs.to_string();
    let resp = call_etp(
        binding_idx,
        VERB_SET,
        0,
        key.as_bytes(),
        &[(b"ttl", ttl.as_bytes())],
        value,
        256,
    )?;
    check_status(&resp)
}

fn resp2_del(binding_idx: u16, key: &str) -> Result<i64, EtpError> {
    let resp = call_etp(binding_idx, VERB_DEL, 0, key.as_bytes(), &[], &[], 256)?;
    check_status(&resp)?;
    parse_i64_body(&resp.body)
}

fn resp2_incr(binding_idx: u16, key: &str) -> Result<i64, EtpError> {
    let resp = call_etp(binding_idx, VERB_INCR, 0, key.as_bytes(), &[], &[], 256)?;
    check_status(&resp)?;
    parse_i64_body(&resp.body)
}

fn resp2_incr_by(binding_idx: u16, key: &str, delta: i64) -> Result<i64, EtpError> {
    let d = delta.to_string();
    let resp = call_etp(
        binding_idx,
        VERB_INCR,
        0,
        key.as_bytes(),
        &[],
        d.as_bytes(),
        256,
    )?;
    check_status(&resp)?;
    parse_i64_body(&resp.body)
}

fn resp2_expire(binding_idx: u16, key: &str, ttl_secs: u64) -> Result<bool, EtpError> {
    let ttl = ttl_secs.to_string();
    let resp = call_etp(
        binding_idx,
        VERB_EXPIRE,
        0,
        key.as_bytes(),
        &[],
        ttl.as_bytes(),
        256,
    )?;
    check_status(&resp)?;
    Ok(parse_i64_body(&resp.body)? == 1)
}

fn resp2_hget(
    binding_idx: u16,
    out_cap: usize,
    key: &str,
    field: &str,
) -> Result<Option<Vec<u8>>, EtpError> {
    let resp = call_etp(
        binding_idx,
        VERB_HGET,
        0,
        key.as_bytes(),
        &[(b"field", field.as_bytes())],
        &[],
        out_cap,
    )?;
    if resp.status == STATUS_NOT_FOUND {
        return Ok(None);
    }
    check_status(&resp)?;
    Ok(Some(resp.body))
}

fn resp2_hset(binding_idx: u16, key: &str, field: &str, value: &[u8]) -> Result<i64, EtpError> {
    let resp = call_etp(
        binding_idx,
        VERB_HSET,
        0,
        key.as_bytes(),
        &[(b"field", field.as_bytes())],
        value,
        256,
    )?;
    check_status(&resp)?;
    parse_i64_body(&resp.body)
}

fn resp2_raw(
    binding_idx: u16,
    out_cap: usize,
    cmd: &str,
    args: &[&[u8]],
) -> Result<Option<Vec<u8>>, EtpError> {
    let meta: Vec<(&[u8], &[u8])> = args.iter().map(|a| (b"a".as_slice(), *a)).collect();
    let resp = call_etp(
        binding_idx,
        VERB_RAW,
        0,
        cmd.as_bytes(),
        &meta,
        &[],
        out_cap,
    )?;
    if resp.status == STATUS_NOT_FOUND {
        return Ok(None);
    }
    check_status(&resp)?;
    Ok(Some(resp.body))
}

fn parse_i64_body(body: &[u8]) -> Result<i64, EtpError> {
    core::str::from_utf8(body)
        .ok()
        .and_then(|s| s.trim().parse::<i64>().ok())
        .ok_or_else(|| EtpError::Protocol("expected integer reply".into()))
}

macro_rules! define_resp2_client {
    ($name:ident, $kind:literal) => {
        #[derive(Debug, Clone, Copy)]
        pub struct $name {
            binding_idx: u16,
            out_cap: usize,
        }

        impl EtpClient for $name {
            const KIND: &'static str = $kind;

            #[inline]
            fn from_binding_idx(binding_idx: u16) -> Self {
                Self {
                    binding_idx,
                    out_cap: DEFAULT_OUT_CAP,
                }
            }
        }

        impl $name {
            #[inline]
            pub fn with_response_cap(mut self, bytes: usize) -> Self {
                self.out_cap = bytes.max(256);
                self
            }

            pub fn get(&self, key: &str) -> Result<Option<Vec<u8>>, EtpError> {
                resp2_get(self.binding_idx, self.out_cap, key)
            }

            pub fn get_str(&self, key: &str) -> Result<Option<String>, EtpError> {
                resp2_get_str(self.binding_idx, self.out_cap, key)
            }

            pub fn set(&self, key: &str, value: impl AsRef<[u8]>) -> Result<(), EtpError> {
                resp2_set(self.binding_idx, key, value.as_ref())
            }

            pub fn set_ex(
                &self,
                key: &str,
                value: impl AsRef<[u8]>,
                ttl_secs: u64,
            ) -> Result<(), EtpError> {
                resp2_set_ex(self.binding_idx, key, value.as_ref(), ttl_secs)
            }

            pub fn del(&self, key: &str) -> Result<i64, EtpError> {
                resp2_del(self.binding_idx, key)
            }

            pub fn incr(&self, key: &str) -> Result<i64, EtpError> {
                resp2_incr(self.binding_idx, key)
            }

            pub fn incr_by(&self, key: &str, delta: i64) -> Result<i64, EtpError> {
                resp2_incr_by(self.binding_idx, key, delta)
            }

            pub fn expire(&self, key: &str, ttl_secs: u64) -> Result<bool, EtpError> {
                resp2_expire(self.binding_idx, key, ttl_secs)
            }

            pub fn hget(&self, key: &str, field: &str) -> Result<Option<Vec<u8>>, EtpError> {
                resp2_hget(self.binding_idx, self.out_cap, key, field)
            }

            pub fn hset(
                &self,
                key: &str,
                field: &str,
                value: impl AsRef<[u8]>,
            ) -> Result<i64, EtpError> {
                resp2_hset(self.binding_idx, key, field, value.as_ref())
            }

            pub fn raw(&self, cmd: &str, args: &[&[u8]]) -> Result<Option<Vec<u8>>, EtpError> {
                resp2_raw(self.binding_idx, self.out_cap, cmd, args)
            }
        }
    };
}

define_resp2_client!(Redis, "redis");
define_resp2_client!(Valkey, "valkey");
define_resp2_client!(Dragonfly, "dragonfly");
define_resp2_client!(AwsElastiCache, "aws_elasticache");
define_resp2_client!(GcpMemorystore, "gcp_memorystore");
