package com.dmitrymrsh.mai.ir.crawler;

import java.io.IOException;
import java.io.InputStream;
import java.net.CookieManager;
import java.net.CookiePolicy;
import java.net.URI;
import java.net.URISyntaxException;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.time.Duration;
import java.time.Instant;
import java.util.Objects;
import java.util.List;
import java.util.Locale;
import java.util.Scanner;
import java.util.ArrayList;
import java.util.Base64;
import java.util.concurrent.TimeUnit;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import com.dmitrymrsh.mai.ir.crawler.config.Config;
import com.dmitrymrsh.mai.ir.crawler.config.SiteConfig;
import com.dmitrymrsh.mai.ir.crawler.util.CrawlerUtil;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.mongodb.MongoWriteException;
import com.mongodb.client.FindIterable;
import com.mongodb.client.MongoCollection;
import com.mongodb.client.MongoDatabase;
import com.mongodb.client.model.Filters;
import com.mongodb.client.model.FindOneAndUpdateOptions;
import com.mongodb.client.model.ReturnDocument;
import com.mongodb.client.model.Updates;
import org.bson.Document;
import org.jsoup.Jsoup;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import javax.xml.parsers.DocumentBuilder;
import javax.xml.parsers.DocumentBuilderFactory;

public class Crawler {

    private final Config config;
    private final MongoCollection<Document> docsCollection;
    private final MongoCollection<Document> queueCollection;
    private final HttpClient httpClient;
    private final ObjectMapper objectMapper;
    private final Logger logger;

    public Crawler(MongoDatabase database, Config config) {
        this.config = config;
        this.docsCollection = database.getCollection(config.db().docsCollection());
        this.queueCollection = database.getCollection(config.db().queueCollection());
        this.httpClient = httpClient();
        this.objectMapper = new ObjectMapper();
        this.logger = LoggerFactory.getLogger(Crawler.class);
    }

    // region - public API

    public void start() {
        Runtime.getRuntime().addShutdownHook(new Thread(() -> logger.info("Shutdown requested")));

        resetStuckItems();

        for (SiteConfig site : config.sites()) {
            try {
                final String sitemap = discoverFirstSitemap(site.url());

                if (Objects.isNull(sitemap)) {
                    logger.warn("No sitemap found for {}", site.url());
                    continue;
                }

                logger.info("Using sitemap {} for {}", sitemap, site.url());

                List<String> urls = parseSitemap(sitemap, (int) config.logic().maxDocsPerSite());

                enqueueUrls(urls, site.name());

            } catch (Exception ex) {
                logger.error("Failed to discover/enqueue for {} : {}", site.url(), ex.getMessage());
            }
        }

        while (true) {
            requeueOldDocs();

            Document task = fetchNextPendingTask();

            if (Objects.isNull(task)) {
                logger.info("Crawling finished");
                break;
            }

            long delay = Objects.nonNull(config.logic())
                ? config.logic().delayMs()
                : 500;

            String url = task.getString("url");
            String source = task.getString("source");

            try {
                processUrl(url, source);
            } catch (Exception ex) {
                logger.error("Error crawling {} : {}", url, ex.getMessage());
                markTaskFailed(url, ex.getMessage());
            }

            try {
                TimeUnit.MILLISECONDS.sleep(delay);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
    }

    // endregion

    // region - helper methods

    private HttpClient httpClient() {
        CookieManager cookieManager = new CookieManager();
        cookieManager.setCookiePolicy(CookiePolicy.ACCEPT_ALL);

        return HttpClient.newBuilder()
            .followRedirects(HttpClient.Redirect.NORMAL)
            .connectTimeout(Duration.ofSeconds(20))
            .cookieHandler(cookieManager)
            .build();
    }

    private HttpRequest.Builder httpRequest(URI uri) {
        return HttpRequest.newBuilder()
            .uri(uri)
            .GET()
            .header("User-Agent", config.http().userAgent())
            .header("Accept", config.http().accept())
            .header("Accept-Language", config.http().acceptLanguage())
            .header("Referer", "%s://%s/".formatted(uri.getScheme(), uri.getHost()));
    }

    private void resetStuckItems() {
        long cutoff = Instant.now().getEpochSecond() - config.logic().stuckTimeoutSeconds();

        var res = queueCollection.updateMany(
            Filters.and(Filters.eq("status", "in_progress"),
            Filters.lt("statusUpdatedAt", cutoff)),
            Updates.combine(Updates.set("status", "pending"),
            Updates.set("statusUpdatedAt", Instant.now().getEpochSecond()))
        );

        logger.info("Reset stuck in_progress items: {}", res.getModifiedCount());
    }

    private void enqueueUrls(final List<String> urls, String source) {
        int added = 0;

        for (String url : urls) {
            if (added >= config.logic().maxDocsPerSite()) {
                break;
            }

            String norm = CrawlerUtil.normalizeUrl(url);
            Document document = new Document("url", norm)
                .append("source", source)
                .append("status", "pending")
                .append("createdAt", Instant.now().getEpochSecond())
                .append("statusUpdatedAt", Instant.now().getEpochSecond());

            try {
                queueCollection.insertOne(document);
                added++;
            } catch (MongoWriteException ex) {
                logger.error(ex.getMessage());
            }
        }

        logger.info("Enqueued {} URLs for {}", added, source);
    }

    private String discoverFirstSitemap(final String siteUrl) throws Exception {
        URI site = new URI(siteUrl);
        String robotsUrl = site.getScheme() + "://" + site.getHost() + "/robots.txt";
        HttpRequest request = httpRequest(URI.create(robotsUrl)).build();
        HttpResponse<String> response;

        try {
            response = httpClient.send(request, HttpResponse.BodyHandlers.ofString());
        } catch (Exception ex) {
            logger.error(ex.getMessage());
            return null;
        }

        if (response.statusCode() != 200) {
            logger.error("Bad status code: {}", response.statusCode());
            return null;
        }

        Scanner scanner = new Scanner(response.body());

        while (scanner.hasNextLine()) {
            String line = scanner.nextLine().trim();

            if (line.toLowerCase(Locale.ROOT).startsWith("sitemap:")) {
                return line.substring(line.indexOf(":") + 1).trim();
            }
        }

        return null;
    }

    private List<String> parsePlainSitemap(final String sitemapUrl, final int maxUrls) throws Exception {
        List<String> urls = new ArrayList<>();
        HttpRequest request = httpRequest(URI.create(sitemapUrl)).build();
        HttpResponse<InputStream> response = httpClient.send(request, HttpResponse.BodyHandlers.ofInputStream());

        if (response.statusCode() != 200) {
            return urls;
        }

        DocumentBuilderFactory dbf = DocumentBuilderFactory.newInstance();
        DocumentBuilder db = dbf.newDocumentBuilder();
        org.w3c.dom.Document document = db.parse(response.body());
        document.getDocumentElement().normalize();

        var urlNodes = document.getElementsByTagName("url");

        for (int i = 0; i < urlNodes.getLength() && urls.size() < maxUrls; i++) {
            org.w3c.dom.Element element = (org.w3c.dom.Element) urlNodes.item(i);
            var locs = element.getElementsByTagName("loc");

            if (locs.getLength() > 0) {
                String loc = locs.item(0).getTextContent().trim();
                urls.add(loc);
            }
        }

        return urls;
    }

    private List<String> parseSitemap(final String sitemapUrl, int maxUrls) throws Exception {
        List<String> urls = new ArrayList<>();
        HttpRequest request = httpRequest(URI.create(sitemapUrl)).build();
        HttpResponse<InputStream> response = httpClient.send(request, HttpResponse.BodyHandlers.ofInputStream());

        if (response.statusCode() != 200) {
            throw new IOException("Failed to download sitemap: " + response.statusCode());
        }

        DocumentBuilderFactory dbf = DocumentBuilderFactory.newInstance();
        DocumentBuilder db = dbf.newDocumentBuilder();
        org.w3c.dom.Document document = db.parse(response.body());
        document.getDocumentElement().normalize();

        var sitemaps = document.getElementsByTagName("sitemap");

        if (sitemaps.getLength() > 0) {
            for (int i = 0; i < sitemaps.getLength() && urls.size() < maxUrls; i++) {
                org.w3c.dom.Element s = (org.w3c.dom.Element) sitemaps.item(i);
                var locs = s.getElementsByTagName("loc");
                if (locs.getLength() > 0) {
                    String loc = locs.item(0).getTextContent().trim();
                    urls.addAll(parsePlainSitemap(loc, maxUrls - urls.size()));
                }
            }

            return urls;
        }

        urls.addAll(parsePlainSitemap(sitemapUrl, maxUrls));
        return urls;
    }

    private void requeueOldDocs() {
        long revisitCutoff = Instant.now().getEpochSecond() - config.logic().resistIntervalSeconds();

        FindIterable<Document> oldDocs = docsCollection.find(Filters.lt("crawledAt", revisitCutoff))
            .limit(1000);
        int enqueued = 0;

        for (Document document : oldDocs) {
            String url = document.getString("url");
            String source = document.getString("source");
            Document existing = queueCollection.find(Filters.eq("url", url)).first();

            if (Objects.nonNull(existing)) {
                Document q = new Document("url", url)
                    .append("source", source)
                    .append("status", "pending")
                    .append("createdAt", Instant.now().getEpochSecond())
                    .append("statusUpdatedAt", Instant.now().getEpochSecond());

                try {
                    queueCollection.insertOne(q);
                    enqueued++;
                } catch (MongoWriteException ex) {
                    // do nothing
                }
            }
        }

        if (enqueued > 0) {
            logger.info("Re-enqueued {} old docs for revisit", enqueued);
        }
    }

    private Document fetchNextPendingTask() {
        Document query = new Document("status", "pending");
        Document update = new Document("$set",
            new Document("status", "in_progress")
                .append("statusUpdatedAt", Instant.now().getEpochSecond())
                .append("lastAttemptAt", Instant.now().getEpochSecond())
        );
        FindOneAndUpdateOptions opt = new FindOneAndUpdateOptions()
            .returnDocument(ReturnDocument.AFTER);
        return queueCollection.findOneAndUpdate(query, update, opt);
    }

    private void processUrl(final String url, final String source) throws Exception {
        Document existingDoc = docsCollection.find(Filters.eq("url", url)).first();

        HttpRequest.Builder req = httpRequest(URI.create(url));

        HttpResponse<byte[]> resp = httpClient.send(req.build(), HttpResponse.BodyHandlers.ofByteArray());

        int code = resp.statusCode();
        if (code == 304) {
            if (existingDoc != null) {
                docsCollection.updateOne(
                    Filters.eq("url", url),
                    Updates.combine(Updates.set("crawledAt", Instant.now().getEpochSecond()))
                );
            }
            markTaskDone(url);
            return;
        }

        if (code >= 400) {
            throw new IOException();
        }

        byte[] body = resp.body();
        String charset = detectCharset(resp, body);
        String bodyStr = new String(body, charset);

        String contentHash = sha256Base64(body);

        boolean changed = true;
        if (existingDoc != null) {
            String oldHash = existingDoc.getString("contentHash");
            if (oldHash != null && oldHash.equals(contentHash)) changed = false;
        }

        if (changed) {
            Document doc = new Document("url", url)
                .append("rawHtml", bodyStr)
                .append("htmlSize", body.length)
                .append("title", Jsoup.parse(bodyStr).title())
                .append("source", source)
                .append("crawledAt", Instant.now().getEpochSecond())
                .append("contentHash", contentHash);

            docsCollection.replaceOne(
                Filters.eq("url", url),
                doc,
                new com.mongodb.client.model.ReplaceOptions().upsert(true)
            );

            logger.info("Stored/updated {}", url);
        } else {
            docsCollection.updateOne(Filters.eq("url", url),
                Updates.set("crawledAt", Instant.now().getEpochSecond()));
            logger.info("Unchanged {}", url);
        }
        markTaskDone(url);
    }

    private static String detectCharset(HttpResponse<byte[]> response, byte[] body) {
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

    private static String sha256Base64(byte[] data) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        byte[] h = md.digest(data);
        return Base64.getEncoder().encodeToString(h);
    }

    private void markTaskDone(String url) {
        queueCollection.updateOne(
            Filters.eq("url", url),
            Updates.combine(
                Updates.set("status", "done"),
                Updates.set("statusUpdatedAt", Instant.now().getEpochSecond())
            )
        );
    }

    private void markTaskFailed(String url, String reason) {
        queueCollection.updateOne(
            Filters.eq("url", url),
            Updates.combine(
                Updates.set("status", "failed"),
                Updates.set("lastError", reason),
                Updates.set("statusUpdatedAt", Instant.now().getEpochSecond())
            ));
    }

    // endregion

}
