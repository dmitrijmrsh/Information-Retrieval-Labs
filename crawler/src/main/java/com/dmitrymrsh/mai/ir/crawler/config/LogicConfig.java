package com.dmitrymrsh.mai.ir.crawler;

public record LogicConfig(
    long delayMs,
    long resistIntervalSeconds,
    long maxDocsPerSite,
    long stuckTimeoutSeconds,
    String userAgent,
    String accept,
    String acceptLanguage
) {
}
