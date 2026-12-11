package dev.velda.sdk;

@FunctionalInterface
public interface ScriptHandler {
    Action handle(Request req);
}
