package main

import "github.com/phucle996/velda-container-sdk/go/velda"

func init() {
	velda.HandleScript(func(req *velda.Request) velda.Action {
		expected := req.EnvOr("API_KEY", "demo-key")
		if key, ok := req.Header("x-api-key"); ok && key == expected {
			req.SetHeader("x-auth-verified", "1")
			return velda.Continue()
		}
		return velda.Reject(401, "missing or invalid x-api-key")
	})
}

func main() {}
