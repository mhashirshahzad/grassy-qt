package dev.grassy.bridge;

import org.bukkit.plugin.java.JavaPlugin;

public final class GrassyPaperBridge extends JavaPlugin {
    @Override
    public void onEnable() {
        GrassyPaperAdapter.enable(this);
    }
}
