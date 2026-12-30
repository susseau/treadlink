// The server gives the TreadLink panel today's Garmin Coach workout as device steps, and saves
// finished TreadLink workouts.
package main

import (
	"context"
	"errors"
	"fmt"
	"log"
	"net/http"
	"net/url"
	"os"
	"os/signal"
	"strings"
	"syscall"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/api"
	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
	"github.com/susseau/treadlink/garmin-sync/internal/recording"
	"github.com/susseau/treadlink/garmin-sync/internal/today"
	"github.com/susseau/treadlink/garmin-sync/internal/token"
	"github.com/susseau/treadlink/garmin-sync/internal/treadlink"
)

// version is set by the build: -ldflags "-X main.version=<version>"
var version = "dev"

const (
	shutdownTimeout   = 20 * time.Second
	readHeaderTimeout = 10 * time.Second
	recordingsDir     = "/data/workouts"
)

type config struct {
	listenAddr string
	tokenFile  string
	origins    []string
	// Empty when workouts are not saved
	treadlinkURL  string
	recordingsDir string
}

func main() {
	settings, err := loadConfig()
	if err != nil {
		log.Fatalf("configuration: %v", err)
	}
	garminClient := garmin.NewClient()
	tokens := newTokens(settings, garminClient)
	server := &http.Server{
		Addr:              settings.listenAddr,
		Handler:           newHandler(settings, newService(tokens, garminClient, time.Now), tokens),
		ReadHeaderTimeout: readHeaderTimeout,
	}
	terminated, stop := signal.NotifyContext(context.Background(), syscall.SIGTERM)
	defer stop()
	go tokens.Run(terminated)
	if recorder := newRecorder(settings); recorder != nil {
		go recorder.Run(terminated)
	}
	log.Printf("garmin-sync %s listens on %s", version, settings.listenAddr)
	if err := serveUntilTerminated(terminated, server); err != nil {
		log.Fatalf("server: %v", err)
	}
}

func loadConfig() (config, error) {
	origins := panelOrigins(os.Getenv("PANEL_ORIGINS"))
	if len(origins) == 0 {
		return config{}, errors.New("PANEL_ORIGINS is empty")
	}
	treadlinkURL, err := treadlinkAddress(os.Getenv("TREADLINK_URL"))
	if err != nil {
		return config{}, err
	}
	return config{
		listenAddr:    envOr("LISTEN_ADDR", "127.0.0.1:8090"),
		tokenFile:     envOr("TOKEN_FILE", "/data/token.json"),
		origins:       origins,
		treadlinkURL:  treadlinkURL,
		recordingsDir: recordingsDir,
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

// treadlinkAddress drops the trailing slash, because the client adds paths that start with one.
func treadlinkAddress(value string) (string, error) {
	address := strings.TrimRight(strings.TrimSpace(value), "/")
	if address == "" {
		return "", nil
	}
	parsed, err := url.Parse(address)
	if err != nil || (parsed.Scheme != "http" && parsed.Scheme != "https") || parsed.Host == "" {
		return "", fmt.Errorf("TREADLINK_URL is not an http address: %q", address)
	}
	return address, nil
}

func envOr(name, fallback string) string {
	if value := os.Getenv(name); value != "" {
		return value
	}
	return fallback
}

func newTokens(settings config, garminClient *garmin.Client) *token.Source {
	return token.NewSource(token.File{Path: settings.tokenFile}, garminClient.Refresh)
}

func newService(tokens *token.Source, garminClient *garmin.Client, now func() time.Time) *today.Service {
	return &today.Service{
		Garmin: garminClient,
		Tokens: tokens,
		Now:    now,
	}
}

// newRecorder returns nil when no TreadLink address is set.
func newRecorder(settings config) *recording.Recorder {
	if settings.treadlinkURL == "" {
		return nil
	}
	return &recording.Recorder{
		TreadLink: &treadlink.Client{HTTP: http.DefaultClient, BaseURL: settings.treadlinkURL},
		Store:     recording.Store{Dir: settings.recordingsDir},
		Now:       time.Now,
	}
}

func newHandler(settings config, service *today.Service, tokens *token.Source) http.Handler {
	return api.New(api.Config{
		Today:         service.Today,
		LoginRequired: tokens.LoginRequired,
		Origins:       settings.origins,
		Version:       version,
	})
}

// serveUntilTerminated lets the requests in progress finish after terminated ends, for at most
// shutdownTimeout.
func serveUntilTerminated(terminated context.Context, server *http.Server) error {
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
