package com.dmitrymrsh.mai.ir.crawler;

import com.dmitrymrsh.mai.ir.crawler.config.Config;
import com.dmitrymrsh.mai.ir.crawler.core.Crawler;
import com.mongodb.client.MongoClient;
import com.mongodb.client.MongoClients;
import com.mongodb.client.MongoDatabase;
import org.slf4j.LoggerFactory;
import org.slf4j.Logger;
import java.nio.file.Path;

public class Main {

    private static final Logger logger = LoggerFactory.getLogger(Main.class);

    public static void main(String[] args) throws Exception {
        Config config = Config.of(Path.of(args[0]));

        logger.info("Loaded config");

        try (MongoClient mongoClient = MongoClients.create(config.db().uri())) {
            MongoDatabase db = mongoClient.getDatabase(config.db().name());
            Crawler crawler = new Crawler(db, config);
            crawler.start();
        }
    }

}
