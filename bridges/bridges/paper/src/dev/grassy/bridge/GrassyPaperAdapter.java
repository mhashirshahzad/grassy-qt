package dev.grassy.bridge;

import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Base64;
import java.util.Collections;
import java.util.List;
import java.util.logging.Logger;

final class GrassyPaperAdapter {
    private static final String COMMAND_NAME = "grassy-complete";
    private static final String RESPONSE_PREFIX = "GRASSY_COMPLETION:";
    private static final String READY_MARKER = "GRASSY_COMPLETION_BRIDGE_READY";

    private GrassyPaperAdapter() {}

    static void enable(Object plugin) {
        try {
            ClassLoader loader = plugin.getClass().getClassLoader();
            Class<?> executorType = Class.forName("org.bukkit.command.CommandExecutor", true, loader);
            Object executor = Proxy.newProxyInstance(
                loader,
                new Class<?>[] { executorType },
                (proxy, method, args) -> {
                    if (method.getName().equals("onCommand")) {
                        handleCommand(loader, args);
                        return true;
                    }
                    if (method.getName().equals("toString"))
                        return "GrassyPaperCommandExecutor";
                    if (method.getName().equals("hashCode"))
                        return System.identityHashCode(proxy);
                    if (method.getName().equals("equals"))
                        return proxy == args[0];
                    return null;
                });

            Object command = plugin.getClass()
                .getMethod("getCommand", String.class)
                .invoke(plugin, COMMAND_NAME);
            if (command == null)
                throw new IllegalStateException("command is missing from plugin.yml");
            command.getClass().getMethod("setExecutor", executorType).invoke(command, executor);

            Object logger = plugin.getClass().getMethod("getLogger").invoke(plugin);
            ((Logger) logger).info(READY_MARKER);
        } catch (ReflectiveOperationException | RuntimeException error) {
            throw new IllegalStateException("Could not register Grassy's Paper completion bridge", error);
        }
    }

    private static void handleCommand(ClassLoader loader, Object[] call) {
        if (call == null || call.length < 4)
            return;

        Object sender = call[0];
        String[] args = (String[]) call[3];
        if (args.length != 2 || !args[0].matches("[0-9]+"))
            return;

        try {
            Class<?> consoleType = Class.forName("org.bukkit.command.ConsoleCommandSender", true, loader);
            if (!consoleType.isInstance(sender))
                return;
        } catch (ClassNotFoundException ignored) {
            return;
        }

        String requestId = args[0];
        List<String> suggestions = Collections.emptyList();
        try {
            String commandLine;
            if (args[1].equals("~")) {
                commandLine = "";
            } else {
                commandLine = new String(Base64.getUrlDecoder().decode(args[1]), StandardCharsets.UTF_8);
            }
            if (commandLine.startsWith("/"))
                commandLine = commandLine.substring(1);

            Class<?> serverType = Class.forName("org.bukkit.Server", true, loader);
            Class<?> bukkitType = Class.forName("org.bukkit.Bukkit", true, loader);
            Class<?> commandMapType = Class.forName("org.bukkit.command.CommandMap", true, loader);
            Class<?> senderType = Class.forName("org.bukkit.command.CommandSender", true, loader);
            Object server = bukkitType.getMethod("getServer").invoke(null);
            Object commandMap = serverType.getMethod("getCommandMap").invoke(server);
            Method tabComplete = commandMapType.getMethod("tabComplete", senderType, String.class);
            Object result = tabComplete.invoke(commandMap, sender, commandLine);
            if (result instanceof List<?>) {
                List<String> values = new ArrayList<>();
                for (Object value : (List<?>) result) {
                    if (!(value instanceof String))
                        continue;
                    String suggestion = (String) value;
                    if (suggestion.isEmpty() || isBridgeCommand(suggestion))
                        continue;
                    values.add(suggestion);
                }
                suggestions = values;
            }
        } catch (ReflectiveOperationException | IllegalArgumentException ignored) {
            // Return an empty result if a platform or plugin completer fails.
        }

        StringBuilder payload = new StringBuilder();
        Base64.Encoder encoder = Base64.getUrlEncoder().withoutPadding();
        for (String suggestion : suggestions) {
            if (payload.length() > 0)
                payload.append(',');
            payload.append(encoder.encodeToString(suggestion.getBytes(StandardCharsets.UTF_8)));
        }

        try {
            Class<?> senderType = Class.forName("org.bukkit.command.CommandSender", true, loader);
            senderType.getMethod("sendMessage", String.class)
                .invoke(sender, RESPONSE_PREFIX + requestId + ":" + payload);
        } catch (ReflectiveOperationException ignored) {
            // Grassy treats a missing response like an empty suggestion list.
        }
    }

    private static boolean isBridgeCommand(String suggestion) {
        String normalized = suggestion.toLowerCase(java.util.Locale.ROOT);
        return normalized.equals(COMMAND_NAME) || normalized.endsWith(":" + COMMAND_NAME);
    }
}
