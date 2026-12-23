// Tests the login in the browser: a function in place of the browser checks the Garmin address
// and calls the return address with a ticket. No request leaves this computer.
// Nothing to clean up: Ticket closes its own server.
// Run: go -C garmin-sync test ./internal/login
package login_test

import (
	"context"
	"io"
	"net/http"
	"net/url"
	"regexp"
	"strings"
	"testing"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/login"
)

var localAddress = regexp.MustCompile(`^http://127\.0\.0\.1:[0-9]+$`)

func TestTicket(t *testing.T) {
	t.Run("ticket from the browser", ticketFromTheBrowser)
	t.Run("other requests are ignored", otherRequestsAreIgnored)
	t.Run("no login", noLogin)
}

func ticketFromTheBrowser(t *testing.T) {
	var service string
	open := func(address string) error {
		service = assertSignInAddress(t, address)
		page := visit(t, service+"/?ticket=ST-1")
		if want := "Login finished, you can close this tab."; !strings.Contains(page, want) {
			t.Errorf("page after the login = %q, want %q", page, want)
		}
		return nil
	}

	ticket, serviceURL, err := login.Ticket(timeLimit(t), open)

	if err != nil {
		t.Fatalf("Ticket: %v", err)
	}
	if ticket != "ST-1" {
		t.Errorf("ticket = %q, want ST-1", ticket)
	}
	if serviceURL != service {
		t.Errorf("serviceURL = %q, want the service parameter %q", serviceURL, service)
	}
}

func otherRequestsAreIgnored(t *testing.T) {
	open := func(address string) error {
		service := query(t, address).Get("service")
		visit(t, service+"/favicon.ico")
		visit(t, service+"/?ticket=ST-1")
		return nil
	}

	ticket, _, err := login.Ticket(timeLimit(t), open)

	if err != nil {
		t.Fatalf("Ticket: %v", err)
	}
	if ticket != "ST-1" {
		t.Errorf("ticket = %q, want ST-1", ticket)
	}
}

func noLogin(t *testing.T) {
	ctx, cancel := context.WithCancel(timeLimit(t))
	open := func(string) error {
		cancel()
		return nil
	}

	ticket, _, err := login.Ticket(ctx, open)

	if err == nil {
		t.Fatalf("Ticket returned %q without an error", ticket)
	}
	if want := "no login within the time limit"; !strings.Contains(err.Error(), want) {
		t.Errorf("error = %q, want %q", err, want)
	}
}

// assertSignInAddress checks the Garmin address and returns its service parameter.
func assertSignInAddress(t *testing.T, address string) string {
	t.Helper()
	if page, _, _ := strings.Cut(address, "?"); page != "https://sso.garmin.com/sso/signin" {
		t.Errorf("sign-in page = %q, want https://sso.garmin.com/sso/signin", page)
	}
	parameters := query(t, address)
	service := parameters.Get("service")
	if !localAddress.MatchString(service) {
		t.Errorf("service = %q, want http://127.0.0.1:<port> without a slash", service)
	}
	for _, name := range []string{"source", "redirectAfterAccountLoginUrl", "redirectAfterAccountCreationUrl"} {
		if got := parameters.Get(name); got != service {
			t.Errorf("%s = %q, want the service parameter %q", name, got, service)
		}
	}
	if got := parameters.Get("gauthHost"); got != "https://sso.garmin.com/sso" {
		t.Errorf("gauthHost = %q, want https://sso.garmin.com/sso", got)
	}
	return service
}

func query(t *testing.T, address string) url.Values {
	t.Helper()
	parsed, err := url.Parse(address)
	if err != nil {
		t.Errorf("sign-in address: %v", err)
		return url.Values{}
	}
	return parsed.Query()
}

// visit returns the page a browser would show.
func visit(t *testing.T, address string) string {
	t.Helper()
	browser := http.Client{Timeout: 5 * time.Second}
	response, err := browser.Get(address)
	if err != nil {
		t.Errorf("browser: %v", err)
		return ""
	}
	defer response.Body.Close()
	page, err := io.ReadAll(response.Body)
	if err != nil {
		t.Errorf("browser: %v", err)
	}
	return string(page)
}

// timeLimit keeps a broken login from blocking the tests.
func timeLimit(t *testing.T) context.Context {
	t.Helper()
	ctx, cancel := context.WithTimeout(context.Background(), 15*time.Second)
	t.Cleanup(cancel)
	return ctx
}
