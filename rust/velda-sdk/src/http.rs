use crate::abi::{
    ACTION_CONTINUE, ACTION_REJECT, ACTION_RESPOND, CtxHeader, OP_BODY_SET, OP_HEADER_DEL,
    OP_HEADER_SET, OP_REJECT, OP_RESPOND, OP_SET_STATUS, append_mut_bytes, host_header_del,
    host_header_get, host_header_set, lookup_baked_env, lookup_cloned_header, ptr_slice,
};
use crate::error::Error;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Phase {
    PreRoute,
    PreUpstream,
    PostResponse,
}

impl Phase {
    #[inline]
    pub(crate) fn from_u32(v: u32) -> Self {
        match v {
            0 => Self::PreRoute,
            2 => Self::PostResponse,
            _ => Self::PreUpstream,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Method {
    Unknown,
    Get,
    Post,
    Put,
    Delete,
    Head,
    Options,
    Patch,
    Connect,
    Trace,
    Propfind,
    Proppatch,
    Mkcol,
    Copy,
    Move,
    Lock,
    Unlock,
    Report,
    Search,
    Mkcalendar,
    Bind,
    Unbind,
    Rebind,
    Orderpatch,
    Purge,
}

impl Method {
    #[inline]
    pub(crate) fn from_u32(v: u32) -> Self {
        match v {
            1 => Self::Get,
            2 => Self::Post,
            3 => Self::Put,
            4 => Self::Delete,
            5 => Self::Head,
            6 => Self::Options,
            7 => Self::Patch,
            8 => Self::Connect,
            9 => Self::Trace,
            10 => Self::Propfind,
            11 => Self::Proppatch,
            12 => Self::Mkcol,
            13 => Self::Copy,
            14 => Self::Move,
            15 => Self::Lock,
            16 => Self::Unlock,
            17 => Self::Report,
            18 => Self::Search,
            19 => Self::Mkcalendar,
            20 => Self::Bind,
            21 => Self::Unbind,
            22 => Self::Rebind,
            23 => Self::Orderpatch,
            24 => Self::Purge,
            _ => Self::Unknown,
        }
    }

    pub const fn as_str(self) -> &'static str {
        match self {
            Self::Get => "GET",
            Self::Post => "POST",
            Self::Put => "PUT",
            Self::Delete => "DELETE",
            Self::Head => "HEAD",
            Self::Options => "OPTIONS",
            Self::Patch => "PATCH",
            Self::Connect => "CONNECT",
            Self::Trace => "TRACE",
            Self::Propfind => "PROPFIND",
            Self::Proppatch => "PROPPATCH",
            Self::Mkcol => "MKCOL",
            Self::Copy => "COPY",
            Self::Move => "MOVE",
            Self::Lock => "LOCK",
            Self::Unlock => "UNLOCK",
            Self::Report => "REPORT",
            Self::Search => "SEARCH",
            Self::Mkcalendar => "MKCALENDAR",
            Self::Bind => "BIND",
            Self::Unbind => "UNBIND",
            Self::Rebind => "REBIND",
            Self::Orderpatch => "ORDERPATCH",
            Self::Purge => "PURGE",
            Self::Unknown => "UNKNOWN",
        }
    }
}

pub struct Request {
    ctx: &'static CtxHeader,
}

impl Request {
    #[inline]
    pub(crate) fn new(ctx: &'static CtxHeader) -> Self {
        Self { ctx }
    }

    #[inline]
    pub fn phase(&self) -> Phase {
        Phase::from_u32(self.ctx.phase)
    }

    #[inline]
    pub fn method(&self) -> Method {
        Method::from_u32(self.ctx.method)
    }

    #[inline]
    pub fn status(&self) -> u16 {
        self.ctx.status as u16
    }

    #[inline]
    pub fn path(&self) -> &str {
        // SAFETY: Host guarantees valid UTF-8 path bytes in `[path_ptr..path_ptr+path_len)`.
        let raw = unsafe { ptr_slice(self.ctx.path_ptr, self.ctx.path_len) };
        core::str::from_utf8(raw).unwrap_or("")
    }

    #[inline]
    pub fn query(&self) -> &str {
        // SAFETY: Host guarantees query slice in `[query_ptr..query_ptr+query_len)`.
        let raw = unsafe { ptr_slice(self.ctx.query_ptr, self.ctx.query_len) };
        core::str::from_utf8(raw).unwrap_or("")
    }

    #[inline]
    pub fn client_ip(&self) -> &str {
        // SAFETY: Host guarantees formatted client IP in `[client_ip_ptr..client_ip_ptr+client_ip_len)`.
        let raw = unsafe { ptr_slice(self.ctx.client_ip_ptr, self.ctx.client_ip_len) };
        core::str::from_utf8(raw).unwrap_or("")
    }

    #[inline]
    pub fn body(&self) -> &[u8] {
        // SAFETY: Host guarantees body slice when body buffering is enabled.
        unsafe { ptr_slice(self.ctx.body_ptr, self.ctx.body_len) }
    }

    pub fn body_text(&self) -> Result<&str, Error> {
        core::str::from_utf8(self.body())
            .map_err(|_| Error::bad_request("request body is not valid utf-8"))
    }

    pub fn json<T: serde::de::DeserializeOwned>(&self) -> Result<T, Error> {
        serde_json::from_slice(self.body())
            .map_err(|e| Error::bad_request(format!("invalid json body: {e}")))
    }

    /// Reads an environment variable or sealed secret baked into read-only container memory (~1 ns, 0 hostcalls).
    #[inline]
    pub fn env(&self, key: &str) -> Option<&str> {
        // SAFETY: Host baked read-only `BakedEnvTable` at `[env_buf_ptr..env_buf_ptr+env_buf_len)`.
        let raw = unsafe { ptr_slice(self.ctx.env_buf_ptr, self.ctx.env_buf_len) };
        lookup_baked_env(raw, key)
    }

    /// Reads a request/response header (uses zero-hostcall cloned table if available, otherwise `velda::header_get`).
    pub fn header(&self, name: &str) -> Option<String> {
        if self.ctx.header_buf_ptr != 0 && self.ctx.header_buf_len > 0 {
            // SAFETY: Host populated flat header table in arena.
            let raw = unsafe { ptr_slice(self.ctx.header_buf_ptr, self.ctx.header_buf_len) };
            return lookup_cloned_header(raw, name).map(ToString::to_string);
        }
        let mut buf = [0u8; 4096];
        let nb = name.as_bytes();
        // SAFETY: `nb` and `buf` are valid guest memory slices.
        let n = unsafe {
            host_header_get(
                nb.as_ptr() as i32,
                nb.len() as i32,
                buf.as_mut_ptr() as i32,
                buf.len() as i32,
            )
        };
        if n < 0 {
            return None;
        }
        core::str::from_utf8(&buf[..n as usize])
            .ok()
            .map(ToString::to_string)
    }

    pub fn set_header(&mut self, name: &str, value: &str) {
        if self.ctx.header_buf_ptr != 0 {
            let kb = name.as_bytes();
            let vb = value.as_bytes();
            let klen = (kb.len() as u16).to_le_bytes();
            let vlen = (vb.len() as u16).to_le_bytes();
            let _ = append_mut_bytes(&[&[OP_HEADER_SET], &klen, &vlen, kb, vb]);
        } else {
            let kb = name.as_bytes();
            let vb = value.as_bytes();
            // SAFETY: `kb` and `vb` are valid guest memory slices.
            unsafe {
                host_header_set(
                    kb.as_ptr() as i32,
                    kb.len() as i32,
                    vb.as_ptr() as i32,
                    vb.len() as i32,
                );
            }
        }
    }

    pub fn del_header(&mut self, name: &str) {
        if self.ctx.header_buf_ptr != 0 {
            let kb = name.as_bytes();
            let klen = (kb.len() as u16).to_le_bytes();
            let _ = append_mut_bytes(&[&[OP_HEADER_DEL], &klen, kb]);
        } else {
            let kb = name.as_bytes();
            // SAFETY: `kb` is a valid guest memory slice.
            unsafe {
                host_header_del(kb.as_ptr() as i32, kb.len() as i32);
            }
        }
    }

    pub fn set_body(&mut self, bytes: &[u8]) {
        let len = (bytes.len() as u32).to_le_bytes();
        let _ = append_mut_bytes(&[&[OP_BODY_SET], &len, bytes]);
    }

    pub fn set_status(&mut self, status: u16) {
        let code = status.to_le_bytes();
        let _ = append_mut_bytes(&[&[OP_SET_STATUS], &code]);
    }
}

#[derive(Debug, Clone)]
pub struct Response {
    pub status: u16,
    pub body: Vec<u8>,
}

impl Response {
    #[inline]
    pub fn bytes(status: u16, body: impl Into<Vec<u8>>) -> Self {
        Self {
            status,
            body: body.into(),
        }
    }

    #[inline]
    pub fn text(status: u16, msg: impl AsRef<str>) -> Self {
        Self {
            status,
            body: msg.as_ref().as_bytes().to_vec(),
        }
    }

    #[inline]
    pub fn ok(body: impl AsRef<str>) -> Self {
        Self::text(200, body)
    }

    pub fn json<T: serde::Serialize>(status: u16, value: &T) -> Self {
        match serde_json::to_vec(value) {
            Ok(body) => Self { status, body },
            Err(e) => Self::text(500, format!("{{\"error\":\"serialize: {e}\"}}")),
        }
    }

    #[inline]
    pub fn json_bytes(status: u16, body: impl Into<Vec<u8>>) -> Self {
        Self {
            status,
            body: body.into(),
        }
    }
}

pub trait IntoResponse {
    fn into_response(self) -> Response;
}

impl IntoResponse for Response {
    #[inline]
    fn into_response(self) -> Response {
        self
    }
}

impl<E: Into<Error>> IntoResponse for Result<Response, E> {
    #[inline]
    fn into_response(self) -> Response {
        match self {
            Ok(resp) => resp,
            Err(e) => {
                let err = e.into();
                Response::json(
                    err.http_status(),
                    &serde_json::json!({ "error": err.message() }),
                )
            }
        }
    }
}

#[derive(Debug, Clone)]
pub enum Action {
    Continue,
    Respond(Response),
    Reject { status: u16, message: Vec<u8> },
}

impl Action {
    #[inline]
    pub fn respond(resp: Response) -> Self {
        Self::Respond(resp)
    }

    #[inline]
    pub fn reject(status: u16, msg: impl AsRef<str>) -> Self {
        Self::Reject {
            status,
            message: msg.as_ref().as_bytes().to_vec(),
        }
    }
}

pub(crate) fn write_response(resp: Response) -> i32 {
    let st = resp.status.to_le_bytes();
    let blen = (resp.body.len() as u32).to_le_bytes();
    let _ = append_mut_bytes(&[&[OP_RESPOND], &st, &blen, &resp.body]);
    ACTION_RESPOND
}

pub(crate) fn write_action(action: Action) -> i32 {
    match action {
        Action::Continue => ACTION_CONTINUE,
        Action::Respond(resp) => write_response(resp),
        Action::Reject { status, message } => {
            let st = status.to_le_bytes();
            let mlen = (message.len() as u32).to_le_bytes();
            let _ = append_mut_bytes(&[&[OP_REJECT], &st, &mlen, &message]);
            ACTION_REJECT
        }
    }
}
