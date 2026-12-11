package dev.velda.sdk;

@FunctionalInterface
public interface ContainerHandler {
    Response handle(Request req);
}
