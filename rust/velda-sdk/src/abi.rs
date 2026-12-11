use core::cell::Cell;
use core::slice;

pub const ACTION_CONTINUE: i32 = 0;
pub const ACTION_RESPOND: i32 = 1;
pub const ACTION_REJECT: i32 = 2;

pub const OP_HEADER_SET: u8 = 1;
pub const OP_HEADER_DEL: u8 = 2;
pub const OP_BODY_SET: u8 = 3;
pub const OP_RESPOND: u8 = 4;
pub const OP_REJECT: u8 = 5;
pub const OP_SET_STATUS: u8 = 6;

const ETP_ENTRY_LEN: usize = 16;

#[cfg(target_arch = "wasm32")]
#[link(wasm_import_module = "velda")]
unsafe extern "C" {
    #[link_name = "header_get"]
    pub(crate) fn host_header_get(name_ptr: i32, name_len: i32, out_ptr: i32, out_cap: i32) -> i32;

    #[link_name = "header_set"]
    pub(crate) fn host_header_set(name_ptr: i32, name_len: i32, val_ptr: i32, val_len: i32) -> i32;

    #[link_name = "header_del"]
    pub(crate) fn host_header_del(name_ptr: i32, name_len: i32) -> i32;

    #[link_name = "etp_call"]
    pub(crate) fn host_etp_call(
        binding_idx: i32,
        req_ptr: i32,
        req_len: i32,
        out_ptr: i32,
        out_cap: i32,
    ) -> i32;
}

#[cfg(not(target_arch = "wasm32"))]
pub(crate) unsafe fn host_header_get(
    _name_ptr: i32,
    _name_len: i32,
    _out_ptr: i32,
    _out_cap: i32,
) -> i32 {
    -2
}

#[cfg(not(target_arch = "wasm32"))]
pub(crate) unsafe fn host_header_set(
    _name_ptr: i32,
    _name_len: i32,
    _val_ptr: i32,
    _val_len: i32,
) -> i32 {
    -2
}

#[cfg(not(target_arch = "wasm32"))]
pub(crate) unsafe fn host_header_del(_name_ptr: i32, _name_len: i32) -> i32 {
    -2
}

#[cfg(not(target_arch = "wasm32"))]
pub(crate) unsafe fn host_etp_call(
    _binding_idx: i32,
    _req_ptr: i32,
    _req_len: i32,
    _out_ptr: i32,
    _out_cap: i32,
) -> i32 {
    -2
}

#[repr(C)]
pub(crate) struct CtxHeader {
    pub phase: u32,
    pub method: u32,
    pub status: u32,
    pub path_ptr: u32,
    pub path_len: u32,
    pub query_ptr: u32,
    pub query_len: u32,
    pub client_ip_ptr: u32,
    pub client_ip_len: u32,
    pub header_buf_ptr: u32,
    pub header_buf_len: u32,
    pub body_ptr: u32,
    pub body_len: u32,
    pub mut_log_ptr: u32,
    pub mut_log_cap: u32,
    pub mut_log_len: u32,
    pub log_buf_ptr: u32,
    pub log_buf_cap: u32,
    pub log_written: u32,
    pub log_flags: u32,
    pub env_buf_ptr: u32,
    pub env_buf_len: u32,
    pub etp_buf_ptr: u32,
    pub etp_buf_len: u32,
}

struct ActiveCtx(Cell<*mut CtxHeader>);

// SAFETY: Velda containers execute strictly single-threaded per `ContainerInstance`.
unsafe impl Sync for ActiveCtx {}

static ACTIVE_CTX: ActiveCtx = ActiveCtx(Cell::new(core::ptr::null_mut()));

pub(crate) fn set_active_ctx(ptr: *mut CtxHeader) {
    ACTIVE_CTX.0.set(ptr);
}

#[inline]
pub(crate) fn active_ctx() -> Option<&'static mut CtxHeader> {
    let ptr = ACTIVE_CTX.0.get();
    if ptr.is_null() {
        None
    } else {
        // SAFETY: `ptr` points to the live 96-byte `CtxHeader` for the duration of `velda_handle`.
        Some(unsafe { &mut *ptr })
    }
}

#[inline]
pub(crate) unsafe fn ptr_slice<'a>(ptr: u32, len: u32) -> &'a [u8] {
    if ptr == 0 || len == 0 {
        &[]
    } else {
        // SAFETY: Host populated `(ptr, len)` inside guest linear memory before entering `velda_handle`.
        unsafe { slice::from_raw_parts(ptr as usize as *const u8, len as usize) }
    }
}

#[inline]
fn read_u32(buf: &[u8], off: usize) -> u32 {
    u32::from_le_bytes([buf[off], buf[off + 1], buf[off + 2], buf[off + 3]])
}

#[inline]
fn read_u16(buf: &[u8], off: usize) -> u16 {
    u16::from_le_bytes([buf[off], buf[off + 1]])
}

pub(crate) fn lookup_baked_env<'a>(raw: &'a [u8], key: &str) -> Option<&'a str> {
    if raw.len() < 4 {
        return None;
    }
    let count = read_u32(raw, 0) as usize;
    let kb = key.as_bytes();
    for idx in 0..count {
        let off = 4 + idx * 16;
        if off + 16 > raw.len() {
            return None;
        }
        let klen = read_u32(raw, off) as usize;
        let vlen = read_u32(raw, off + 4) as usize;
        let koff = read_u32(raw, off + 8) as usize;
        let voff = read_u32(raw, off + 12) as usize;
        if klen == kb.len() && raw.get(koff..koff + klen) == Some(kb) {
            return raw
                .get(voff..voff + vlen)
                .and_then(|s| core::str::from_utf8(s).ok());
        }
    }
    None
}

pub(crate) fn lookup_baked_etp<'a>(raw: &'a [u8], etp_id: &str) -> Option<(u16, &'a str)> {
    if raw.len() < 4 {
        return None;
    }
    let count = read_u32(raw, 0) as usize;
    let target = etp_id.as_bytes();
    for idx in 0..count {
        let off = 4 + idx * ETP_ENTRY_LEN;
        if off + ETP_ENTRY_LEN > raw.len() {
            return None;
        }
        let id_off = read_u32(raw, off) as usize;
        let id_len = read_u16(raw, off + 4) as usize;
        let kind_len = read_u16(raw, off + 6) as usize;
        let kind_off = read_u32(raw, off + 8) as usize;
        let binding_idx = read_u16(raw, off + 12);
        if id_len == target.len() && raw.get(id_off..id_off + id_len) == Some(target) {
            let kind = raw
                .get(kind_off..kind_off + kind_len)
                .and_then(|s| core::str::from_utf8(s).ok())?;
            return Some((binding_idx, kind));
        }
    }
    None
}

pub(crate) fn lookup_cloned_header<'a>(raw: &'a [u8], name: &str) -> Option<&'a str> {
    if raw.len() < 8 {
        return None;
    }
    let count = read_u32(raw, 0) as usize;
    let tags_aligned = (count + 3) & !3;
    let entries_off = 8 + tags_aligned;
    for idx in 0..count {
        let e_off = entries_off + idx * 12;
        if e_off + 12 > raw.len() {
            return None;
        }
        let n_off = read_u32(raw, e_off) as usize;
        let v_off = read_u32(raw, e_off + 4) as usize;
        let n_len = read_u16(raw, e_off + 8) as usize;
        let v_len = read_u16(raw, e_off + 10) as usize;
        let Some(nb) = raw.get(n_off..n_off + n_len) else {
            continue;
        };
        if nb.eq_ignore_ascii_case(name.as_bytes()) {
            return raw
                .get(v_off..v_off + v_len)
                .and_then(|v| core::str::from_utf8(v).ok());
        }
    }
    None
}

pub(crate) fn write_log_line(msg: &[u8]) {
    let Some(ctx) = active_ctx() else {
        return;
    };
    if ctx.log_buf_ptr == 0 || ctx.log_buf_cap == 0 {
        return;
    }
    let cap = ctx.log_buf_cap as usize;
    let mut written = (ctx.log_written as usize).min(cap);
    let need = msg.len() + 1;
    let avail = cap.saturating_sub(written);
    if avail == 0 {
        ctx.log_flags |= 1;
        return;
    }
    // SAFETY: Host provisioned `[log_buf_ptr .. log_buf_ptr + log_buf_cap)` as writable memory.
    let buf = unsafe { slice::from_raw_parts_mut(ctx.log_buf_ptr as usize as *mut u8, cap) };
    if need <= avail {
        buf[written..written + msg.len()].copy_from_slice(msg);
        written += msg.len();
        buf[written] = b'\n';
        written += 1;
    } else {
        let copy_len = avail.saturating_sub(1).min(msg.len());
        buf[written..written + copy_len].copy_from_slice(&msg[..copy_len]);
        written += copy_len;
        if written < cap {
            buf[written] = b'\n';
            written += 1;
        }
        ctx.log_flags |= 1;
    }
    ctx.log_written = written as u32;
}

pub(crate) fn append_mut_bytes(chunks: &[&[u8]]) -> bool {
    let Some(ctx) = active_ctx() else {
        return false;
    };
    let total: usize = chunks.iter().map(|c| c.len()).sum();
    let cur = ctx.mut_log_len as usize;
    let cap = ctx.mut_log_cap as usize;
    if ctx.mut_log_ptr == 0 || cur.saturating_add(total) > cap {
        return false;
    }
    // SAFETY: Host provisioned `[mut_log_ptr .. mut_log_ptr + mut_log_cap)` inside guest arena.
    let dst = unsafe { slice::from_raw_parts_mut(ctx.mut_log_ptr as usize as *mut u8, cap) };
    let mut off = cur;
    for chunk in chunks {
        dst[off..off + chunk.len()].copy_from_slice(chunk);
        off += chunk.len();
    }
    ctx.mut_log_len = off as u32;
    true
}
