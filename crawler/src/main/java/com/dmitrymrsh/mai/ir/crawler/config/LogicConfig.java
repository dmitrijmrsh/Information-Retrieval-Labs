package com.dmitrymrsh.mai.ir.crawler.config;

public record LogicConfig(
    long delayMs,
    long resistIntervalSeconds,
    long stuckTimeoutSeconds
) {
}
