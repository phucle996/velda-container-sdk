//go:build tinygo || wasm

package velda

import "unsafe"

//go:wasmimport velda header_get
func hostHeaderGet(namePtr, nameLen, outPtr, outCap int32) int32

//go:wasmimport velda header_set
func hostHeaderSet(namePtr, nameLen, valPtr, valLen int32) int32

//go:wasmimport velda header_del
func hostHeaderDel(namePtr, nameLen int32) int32

//go:wasmimport velda etp_call
func hostEtpCall(bindingIdx, reqPtr, reqLen, outPtr, outCap int32) int32

//go:wasmexport velda_arena_ptr
func veldaArenaPtr() int32 {
	return int32(uintptr(unsafe.Pointer(&exchangeArena[0])))
}

//go:wasmexport velda_arena_len
func veldaArenaLen() int32 {
	return int32(len(exchangeArena))
}

//go:wasmexport velda_handle
func veldaHandle(ctxPtr int32) int32 {
	return dispatchHandle(ctxPtr)
}
