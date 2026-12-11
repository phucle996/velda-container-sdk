mod abi;
pub mod alloc;
pub mod error;
pub mod etp;
pub mod http;

pub use alloc::BumpAllocator;
pub use error::{Error, Result};
pub use etp::clickhouse::ClickHouse;
pub use etp::http_faas::{HttpCall, HttpFaas, HttpReply};
pub use etp::memcached::Memcached;
pub use etp::nats::Nats;
pub use etp::postgres::{FromRow, FromSql, Postgres, Row, ToSql};
pub use etp::redis::{AwsElastiCache, Dragonfly, GcpMemorystore, Redis, Valkey};
pub use etp::vault::Vault;
pub use etp::{EtpClient, EtpError, connect, postgres};
pub use http::{Action, IntoResponse, Method, Phase, Request, Response};
pub use velda_sdk_macros::{FromRow, container, script};

/// Reads an environment variable or sealed secret from the active request context (~1 ns, 0 hostcalls).
#[inline]
pub fn env(key: &str) -> Option<&'static str> {
    let ctx = abi::active_ctx()?;
    // SAFETY: Host baked read-only `BakedEnvTable` at `[env_buf_ptr..env_buf_ptr+env_buf_len)`.
    let raw = unsafe { abi::ptr_slice(ctx.env_buf_ptr, ctx.env_buf_len) };
    abi::lookup_baked_env(raw, key)
}

/// Writes a line into the container's zero-hostcall log buffer (formatted with ISO-8601 ms + req_id by the host).
#[inline]
pub fn log_str(msg: &str) {
    abi::write_log_line(msg.as_bytes());
}

#[macro_export]
macro_rules! log {
    ($($arg:tt)*) => {{
        $crate::log_str(&::std::format!($($arg)*));
    }};
}

#[doc(hidden)]
pub mod __private {
    use crate::abi::{CtxHeader, set_active_ctx};
    use crate::http::{Action, Request, Response, write_action, write_response};

    pub fn run_container(ctx_ptr: i32, f: impl FnOnce(Request) -> Response) -> i32 {
        let ptr = ctx_ptr as usize as *mut CtxHeader;
        set_active_ctx(ptr);
        // SAFETY: `ctx_ptr` points to the live 96-byte `CtxHeader` initialized by the host.
        let req = Request::new(unsafe { &*ptr });
        let resp = f(req);
        let code = write_response(resp);
        set_active_ctx(core::ptr::null_mut());
        code
    }

    pub fn run_script(ctx_ptr: i32, f: impl FnOnce(Request) -> Action) -> i32 {
        let ptr = ctx_ptr as usize as *mut CtxHeader;
        set_active_ctx(ptr);
        // SAFETY: `ctx_ptr` points to the live 96-byte `CtxHeader` initialized by the host.
        let req = Request::new(unsafe { &*ptr });
        let action = f(req);
        let code = write_action(action);
        set_active_ctx(core::ptr::null_mut());
        code
    }
}
