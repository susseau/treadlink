// The server gives the TreadLink panel today's Garmin Coach workout as device steps.
package main

import (
	"context"
	"errors"
	"log"
	"net/http"
	"os"
	"os/signal"
	"strings"
	"syscall"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/api"
	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
	"github.com/susseau/treadlink/garmin-sync/internal/today"
	"github.com/susseau/treadlink/garmin-sync/internal/token"
)

// version is set by the build: -ldflags "-X main.version=<version>"
var version = "dev"

const (
	shutdownTimeout   = 20 * time.Second
	readHeaderTimeout = 10 * time.Second
)

type config struct {
	listenAddr string
	tokenFile  string
	origins    []string
}

func main() {
	settings, err := loadConfig()
	if err != nil {
		log.Fatalf("configuration: %v", err)
	}
	server := &http.Server{
		Addr:              settings.listenAddr,
		Handler:           newHandler(settings, garmin.NewClient(), time.Now),
		ReadHeaderTimeout: readHeaderTimeout,
	}
	log.Printf("garmin-sync %s listens on %s", version, settings.listenAddr)
	if err := serveUntilTerminated(server); err != nil {
		log.Fatalf("server: %v", err)
	}
}

func loadConfig() (config, error) {
	origins := panelOrigins(os.Getenv("PANEL_ORIGINS"))
	if len(origins) == 0 {
		return config{}, errors.New("PANEL_ORIGINS is empty")
	}
	return config{
		listenAddr: envOr("LISTEN_ADDR", "127.0.0.1:8090"),
		tokenFile:  envOr("TOKEN_FILE", "/data/token.json"),
		origins:    origins,
	}, nil
}

// panelOrigins reads comma separated addresses in the form a browser sends in Origin: without
// spaces and without a trailing slash.
func panelOrigins(list string) []string {
	origins := []string{}
	for _, address := range strings.Split(list, ",") {
		origin := strings.TrimRight(strings.TrimSpace(address), "/")
		if origin != "" {
			origins = append(origins, origin)
		}
	}
	return origins
}

func envOr(name, fallback string) string {
	if value := os.Getenv(name); value != "" {
		return value
	}
	return fallback
}

func newHandler(settings config, garminClient *garmin.Client, now func() time.Time) http.Handler {
	tokens := token.NewSource(token.File{Path: settings.tokenFile})
	service := &today.Service{
		Garmin: garminClient,
		Tokens: tokens,
		Now:    now,
	}
	return api.New(api.Config{
		Today:         service.Today,
		LoginRequired: tokens.LoginRequired,
		Origins:       settings.origins,
		Version:       version,
	})
}

// serveUntilTerminated lets the requests in progress finish after SIGTERM, for at most
// shutdownTimeout.
func serveUntilTerminated(server *http.Server) error {
	terminated, stop := signal.NotifyContext(context.Background(), syscall.SIGTERM)
	defer stop()
	failed := make(chan error, 1)
	go func() { failed <- server.ListenAndServe() }()
	select {
	case err := <-failed:
		return err
	case <-terminated.Done():
	}
	deadline, cancel := context.WithTimeout(context.Background(), shutdownTimeout)
	defer cancel()
	return server.Shutdown(deadline)
}
