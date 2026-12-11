package dev.velda.sdk;

public final class Velda {
    private Velda() {}

    public static void handleContainer(ContainerHandler handler) {
        VeldaAbi.registerContainer(handler);
    }

    public static void handleScript(ScriptHandler handler) {
        VeldaAbi.registerScript(handler);
    }
}
