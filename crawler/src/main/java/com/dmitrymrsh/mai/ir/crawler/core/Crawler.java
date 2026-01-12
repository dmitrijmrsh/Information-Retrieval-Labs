package com.dmitrymrsh.mai.ir.crawler.core;

import java.io.IOException;
import java.io.InputStream;
import java.net.CookieManager;
import java.net.CookiePolicy;
import java.net.URI;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.time.Duration;
import java.time.Instant;
import java.util.List;
import java.util.Objects;
import java.util.Collections;
import java.util.Set;
import java.util.LinkedHashSet;
import java.util.HashSet;
import java.util.ArrayDeque;
import java.util.Deque;
import java.util.ArrayList;
import java.util.Scanner;
import java.util.Locale;
import java.util.concurrent.TimeUnit;

import com.dmitrymrsh.mai.ir.crawler.config.Config;
import com.dmitrymrsh.mai.ir.crawler.config.SiteConfig;
import com.dmitrymrsh.mai.ir.crawler.util.CrawlerUtil;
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
import org.jsoup.nodes.Element;
import org.jsoup.select.Elements;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import javax.xml.parsers.DocumentBuilder;
import javax.xml.parsers.DocumentBuilderFactory;

import static com.dmitrymrsh.mai.ir.crawler.util.CrawlerUtil.WIKIPEDIA;

public class Crawler {

    private final Config config;
    private final MongoCollection<Document> docsCollection;
    private final MongoCollection<Document> queueCollection;
    private final HttpClient httpClient;
    private final Logger logger;

    public Crawler(MongoDatabase database, Config config) {
        this.config = config;
        this.docsCollection = database.getCollection(config.db().docsCollection());
        this.queueCollection = database.getCollection(config.db().queueCollection());
        this.httpClient = httpClient();
        this.logger = LoggerFactory.getLogger(Crawler.class);
    }

    // region - public API

    public void start() {
        Runtime.getRuntime().addShutdownHook(new Thread(() -> logger.info("Shutdown requested")));

        resetStuckItems();

        for (SiteConfig site : config.sites()) {
            try {
                List<String> urls;

                if (WIKIPEDIA.equalsIgnoreCase(site.name())) {
                    urls = collectWikiArticleUrls(site.url(), site.urlsToCraw());
                } else {
                    urls = parseSitemap(discoverFirstSitemap(site.url()), site.urlsToCraw());
                }

                logger.info("Found {} urls", urls.size());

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

            String url = task.getString("url");
            String source = task.getString("source");

            try {
                processUrl(url, source);
            } catch (Exception ex) {
                logger.error("Error crawling {} : {}", url, ex.getMessage());
                markTaskFailed(url, ex.getMessage());
            }

            try {
                TimeUnit.MILLISECONDS.sleep(config.logic().delayMs());
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
    }

    // endregion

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

    private void enqueueUrls(List<String> urls, String source) {
        for (String url : urls) {
            String norm = CrawlerUtil.normalizeUrl(url);
            Document document = new Document("url", norm)
                .append("source", source)
                .append("status", "pending")
                .append("createdAt", Instant.now().getEpochSecond())
                .append("statusUpdatedAt", Instant.now().getEpochSecond());

            try {
                queueCollection.insertOne(document);
            } catch (MongoWriteException ex) {
                logger.error(ex.getMessage());
            }
        }

        logger.info("Enqueued {} URLs for {}", urls.size(), source);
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

    private List<String> collectWikiArticleUrls(String categoryUrl, int limit) throws IOException {
        if (limit <= 0) {
            return Collections.emptyList();
        }

        Set<String> collected = new LinkedHashSet<>();
        Set<String> visited = new HashSet<>();
        Deque<String> queue = new ArrayDeque<>();
        queue.add(categoryUrl);

        while (!queue.isEmpty()) {
            String currentUrl = queue.poll();

            if (currentUrl == null) {
                continue;
            }

            if (!visited.add(currentUrl)) {
                continue;
            }

            org.jsoup.nodes.Document doc;
            try {

                HttpRequest request = httpRequest(URI.create(currentUrl)).build();
                HttpResponse<byte[]> response = httpClient.send(request, HttpResponse.BodyHandlers.ofByteArray());
                byte[] body = response.body();
                String charset = CrawlerUtil.detectCharset(response, body);
                String bodyStr = new String(body, charset);
                doc = Jsoup.parse(bodyStr);

            } catch (Exception ex) {
                logger.error("Error crawling: {}", ex.getMessage());
                continue;
            }

            Elements pageAnchors = doc.select("#mw-pages a[href^='/wiki/']");
            for (Element a : pageAnchors) {
                if (collected.size() >= limit) {
                    break;
                }

                String href = a.attr("href");

                String abs = makeAbsoluteWikiArticleUrl(href);

                collected.add(abs);
            }

            if (collected.size() >= limit) {
                break;
            }

            Elements subcatAnchors = doc.select("#mw-subcategories a[href^='/wiki/Category:']");
            for (Element s : subcatAnchors) {
                String href = s.attr("href");

                if (href.isEmpty()) {
                    continue;
                }

                String abs = makeAbsoluteWikiArticleUrl(href);

                if (!visited.contains(abs)) {
                    queue.add(abs);
                }
            }
        }

        return new ArrayList<>(collected);
    }

    private static String makeAbsoluteWikiArticleUrl(String href) {
        String wikiBase = "https://en.wikipedia.org";

        if (href.startsWith("http://") || href.startsWith("https://")) {
            return href;
        }

        if (href.startsWith("/")) {
            return wikiBase + href;
        }

        return wikiBase + "/" + href;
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
        String charset = CrawlerUtil.detectCharset(resp, body);
        String bodyStr = new String(body, charset);

        String contentHash = CrawlerUtil.sha256Base64(body);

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

    private Document fetchNextPendingTask() {
        Document query = new Document("status", "pending");

        Document value = new Document("status", "in_progress")
            .append("statusUpdatedAt", Instant.now().getEpochSecond())
            .append("lastAttemptAt", Instant.now().getEpochSecond());

        Document update = new Document("$set", value);

        FindOneAndUpdateOptions opt = new FindOneAndUpdateOptions()
            .returnDocument(ReturnDocument.AFTER);

        return queueCollection.findOneAndUpdate(query, update, opt);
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
