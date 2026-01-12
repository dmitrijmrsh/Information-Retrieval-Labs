package com.dmitrymrsh.mai.ir.crawler.util;

import java.net.URI;
import java.net.URISyntaxException;
import java.net.http.HttpResponse;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.Base64;
import java.util.Locale;
import java.util.Objects;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

public class CrawlerUtil {

    public static final String WIKIPEDIA = "wikipedia";

    public static String normalizeUrl(final String url) {
        try {
            URI uri = new URI(url.trim());

            String scheme = Objects.isNull(uri.getScheme()) ? "http"
                : uri.getScheme().toLowerCase(Locale.ROOT);

            String host = Objects.isNull(uri.getHost()) ? ""
                :uri.getHost().toLowerCase(Locale.ROOT);

            int port = uri.getPort();

            String path = (Objects.isNull(uri.getPath()) || uri.getPath().isEmpty()) ? "/"
                :uri.getPath();

            String query = uri.getQuery();

            StringBuilder sb = new StringBuilder();

            sb.append(scheme).append("://").append(host);

            if (port != -1 && port != 80 && port != 443) {
                sb.append(":").append(port);
            }
            sb.append(path);

            if (query != null && !query.isEmpty()) {
                sb.append("?").append(query);
            }

            return sb.toString();

        } catch (URISyntaxException ex) {
            return url;
        }
    }

    public static String detectCharset(HttpResponse<byte[]> response, byte[] body) {
        var contentType = response.headers().firstValue("Content-Type").orElse(null);

        if (contentType != null) {
            Matcher m = Pattern.compile("charset=([^\"]+)", Pattern.CASE_INSENSITIVE).matcher(contentType);

            if (m.find()) {
                return m.group(1).trim();
            }
        }

        String snippet = new String(body, 0, Math.min(body.length, 8192), StandardCharsets.ISO_8859_1);
        Matcher m = Pattern.compile("<meta[^>]*charset=\\s*['\"]?([^'\";>]+)", Pattern.CASE_INSENSITIVE)
            .matcher(snippet);
        if (m.find()) return m.group(1).trim();

        return StandardCharsets.UTF_8.name();
    }

    public static String sha256Base64(byte[] data) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        byte[] h = md.digest(data);
        return Base64.getEncoder().encodeToString(h);
    }

}
