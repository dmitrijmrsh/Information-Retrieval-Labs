package com.dmitrymrsh.mai.ir.crawler.config;

public record HttpConfig(
    String userAgent,
    String accept,
    String acceptLanguage
) {
}
