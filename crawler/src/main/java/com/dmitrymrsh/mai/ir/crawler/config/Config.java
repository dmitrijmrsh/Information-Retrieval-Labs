package com.dmitrymrsh.mai.ir.crawler;

import com.fasterxml.jackson.databind.ObjectMapper;
import com.fasterxml.jackson.dataformat.yaml.YAMLFactory;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

public record Config(
    DbConfig db,
    LogicConfig logic,
    List<String> sites
) {

    public static Config of(Path p) throws IOException {
        ObjectMapper yaml = new ObjectMapper(new YAMLFactory());

        try (InputStream inputStream = Files.newInputStream(p)) {
            return yaml.readValue(inputStream, Config.class);
        }
    }
}
