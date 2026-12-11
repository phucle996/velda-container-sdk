package main

import "github.com/phucle996/velda-container-sdk/go/velda"

func init() {
	velda.HandleContainer(func(req *velda.Request) velda.Response {
		faas, err := velda.ConnectHttpFaas("echo-faas")
		if err != nil {
			return velda.ErrResponse(err)
		}
		reply, err := faas.Post("/go-sdk-echo").
			Header("x-velda-sdk", "go-0.1").
			Body([]byte("hello from velda-sdk-go")).
			Send()
		if err != nil {
			return velda.ErrResponse(err)
		}
		velda.Logf("go-etp-demo status=%d bytes=%d", reply.Status, len(reply.Body))
		return velda.JSON(200, map[string]any{
			"sdk":             "velda-sdk-go",
			"etp_id":          "echo-faas",
			"upstream_status": reply.Status,
			"upstream_body":   string(reply.Body),
			"path":            req.Path(),
		})
	})
}

func main() {}
