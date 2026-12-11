use core::alloc::{GlobalAlloc, Layout};
use core::cell::{Cell, UnsafeCell};
use core::ptr;

/// Per-request O(1) bump allocator backed by static linear memory.
/// Never invokes `memory.grow` and resets completely at the end of every `velda_handle` call.
#[repr(C, align(16))]
pub struct BumpAllocator<const N: usize> {
    buf: UnsafeCell<[u8; N]>,
    pos: Cell<usize>,
}

// SAFETY: Velda containers execute strictly single-threaded per `ContainerInstance`.
unsafe impl<const N: usize> Sync for BumpAllocator<N> {}

impl<const N: usize> BumpAllocator<N> {
    pub const fn new() -> Self {
        Self {
            buf: UnsafeCell::new([0u8; N]),
            pos: Cell::new(0),
        }
    }

    #[inline(always)]
    pub fn reset(&self) {
        self.pos.set(0);
    }

    #[inline(always)]
    pub fn used_bytes(&self) -> usize {
        self.pos.get()
    }
}

impl<const N: usize> Default for BumpAllocator<N> {
    fn default() -> Self {
        Self::new()
    }
}

unsafe impl<const N: usize> GlobalAlloc for BumpAllocator<N> {
    #[inline]
    unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
        let align = layout.align().max(1);
        let cur = self.pos.get();
        let aligned = (cur + align - 1) & !(align - 1);
        let Some(end) = aligned.checked_add(layout.size()) else {
            return ptr::null_mut();
        };
        if end > N {
            return ptr::null_mut();
        }
        self.pos.set(end);
        // SAFETY: `aligned < end <= N` within `self.buf`.
        unsafe { (self.buf.get() as *mut u8).add(aligned) }
    }

    #[inline]
    unsafe fn dealloc(&self, _ptr: *mut u8, _layout: Layout) {}

    #[inline]
    unsafe fn realloc(&self, old_ptr: *mut u8, layout: Layout, new_size: usize) -> *mut u8 {
        if new_size <= layout.size() {
            return old_ptr;
        }
        let Ok(new_layout) = Layout::from_size_align(new_size, layout.align()) else {
            return ptr::null_mut();
        };
        // SAFETY: `old_ptr` is valid for `layout.size()`, and `new_ptr` is disjoint and valid for `new_size`.
        unsafe {
            let new_ptr = self.alloc(new_layout);
            if !new_ptr.is_null() {
                ptr::copy_nonoverlapping(old_ptr, new_ptr, layout.size());
            }
            new_ptr
        }
    }
}
