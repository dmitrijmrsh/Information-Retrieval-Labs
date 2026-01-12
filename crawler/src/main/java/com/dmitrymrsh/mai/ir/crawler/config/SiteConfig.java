package com.dmitrymrsh.mai.ir.crawler.config;

public record SiteConfig(
    String url,
    String name,
    int urlsToCraw
) {
}
