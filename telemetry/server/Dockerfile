FROM golang:1.27.5-alpine AS build
WORKDIR /src
COPY go.mod go.sum ./
RUN go mod download && go mod verify
COPY cmd ./cmd
COPY internal ./internal
RUN CGO_ENABLED=0 go build -trimpath -ldflags="-s -w" -o /out/diagd ./cmd/diagd && mkdir /out/data

FROM gcr.io/distroless/static-debian12:nonroot
COPY --from=build /out/diagd /diagd
COPY --from=build --chown=65532:65532 /out/data /data
# temporary files stay on the data volume: the root filesystem is read-only
ENV DIAG_ADDR=0.0.0.0:8787 DIAG_DATA=/data TMPDIR=/data/tmp GOMEMLIMIT=600MiB
USER 65532:65532
EXPOSE 8787
ENTRYPOINT ["/diagd"]
HEALTHCHECK --interval=30s --timeout=10s CMD ["/diagd", "healthcheck"]
