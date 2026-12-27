# Built by tools/garmin/deploy.sh, which passes VERSION
FROM docker.io/library/golang:1.27-alpine AS build
WORKDIR /src
COPY go.mod ./
COPY cmd ./cmd
COPY internal ./internal
ARG VERSION
RUN [ -n "$VERSION" ] || \
  { echo "missing build argument VERSION" >&2; exit 1; }
RUN CGO_ENABLED=0 go build -trimpath \
  -ldflags "-s -w -X main.version=$VERSION" -o /garmin-sync ./cmd/server

FROM gcr.io/distroless/static-debian13:nonroot
WORKDIR /
COPY --from=build /garmin-sync /garmin-sync
ENTRYPOINT ["/garmin-sync"]
