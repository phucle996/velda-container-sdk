//go:build !tinygo && !wasm

package velda

func hostHeaderGet(namePtr, nameLen, outPtr, outCap int32) int32 { return -2 }
func hostHeaderSet(namePtr, nameLen, valPtr, valLen int32) int32 { return -2 }
func hostHeaderDel(namePtr, nameLen int32) int32                 { return -2 }
func hostEtpCall(bindingIdx, reqPtr, reqLen, outPtr, outCap int32) int32 {
	return -2
}
