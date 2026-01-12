FROM maven:3.9.6-eclipse-temurin-17 AS build

WORKDIR /crawler

COPY pom.xml .
RUN mvn dependency:go-offline -B

COPY src ./src
RUN mvn clean package -DskipTests

FROM eclipse-temurin:17-jre-alpine

WORKDIR /crawler

RUN apk add --no-cache ca-certificates && update-ca-certificates

COPY --from=build /crawler/target/crawler-1.0-SNAPSHOT.jar crawler.jar
COPY --from=build /crawler/target/classes/config.yaml config.yaml

ENTRYPOINT ["java", "-jar", "crawler.jar", "config.yaml"]