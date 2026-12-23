# docker build -t seamless-rendezvous rendezvous
# docker run -d --name seamless-rendezvous --restart unless-stopped -p 47800:47800/udp \
#   --read-only --cap-drop ALL --security-opt no-new-privileges --memory 64m --cpus 0.25 \
#   --log-opt max-size=1m --log-opt max-file=2 seamless-rendezvous
FROM rust:1-alpine AS build
WORKDIR /src
COPY Cargo.toml ./
COPY src ./src
RUN cargo test -q && cargo build --release

FROM scratch
COPY --from=build /src/target/release/seamless-rendezvous /seamless-rendezvous
USER 65534:65534
EXPOSE 47800/udp
HEALTHCHECK --interval=30s --timeout=5s CMD ["/seamless-rendezvous", "--check"]
ENTRYPOINT ["/seamless-rendezvous"]
