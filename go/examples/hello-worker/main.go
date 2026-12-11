package main

import "github.com/phucle996/velda-container-sdk/go/velda"

func init() {
	velda.HandleContainer(func(req *velda.Request) velda.Response {
		mode := req.EnvOr("APP_MODE", "default")
		velda.Logf("go-hello method=%s path=%s mode=%s", req.Method().String(), req.Path(), mode)
		return velda.JSON(200, map[string]string{
			"runtime":   "velda-sdk-go",
			"method":    req.Method().String(),
			"path":      req.Path(),
			"client_ip": req.ClientIP(),
			"mode":      mode,
		})
	})
}

func main() {}
