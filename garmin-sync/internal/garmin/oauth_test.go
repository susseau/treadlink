// Tests the token refresh of the Garmin client against a substituted Garmin login server.
// Nothing to clean up: every server is closed by t.Cleanup.
// Run: go -C garmin-sync test ./internal/garmin
package garmin_test

import (
	"context"
	"errors"
	"io"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
)

const tokenPath = "/di-oauth2-service/oauth/token"

var oldToken = garmin.Token{AccessToken: "access-1", RefreshToken: "refresh-1", ClientID: "client-1"}

func TestRefresh(t *testing.T) {
	t.Run("refresh", refresh)
	t.Run("refresh without a new refresh token", refreshWithoutANewRefreshToken)
	t.Run("refresh rejected", refreshRejected)
}

func refresh(t *testing.T) {
	client := garminWithRefresh(t, answer{http.StatusOK,
		`{"access_token":"access-2","refresh_token":"refresh-2","expires_in":65955}`})

	before := time.Now()
	got, err := client.Refresh(context.Background(), oldToken)
	after := time.Now()

	if err != nil {
		t.Fatalf("Refresh: %v", err)
	}
	if got.AccessToken != "access-2" || got.RefreshToken != "refresh-2" || got.ClientID != "client-1" {
		t.Errorf("token = %q, %q of %q, want access-2, refresh-2 of client-1",
			got.AccessToken, got.RefreshToken, got.ClientID)
	}
	if got.RefreshedAt.Before(before) || got.RefreshedAt.After(after) {
		t.Errorf("RefreshedAt = %v, want the moment of the answer, between %v and %v",
			got.RefreshedAt, before, after)
	}
	if want := got.RefreshedAt.Add(65955 * time.Second); !got.ExpiresAt.Equal(want) {
		t.Errorf("ExpiresAt = %v, want %v, 65955 s after the answer", got.ExpiresAt, want)
	}
}

func refreshWithoutANewRefreshToken(t *testing.T) {
	client := garminWithRefresh(t, answer{http.StatusOK, `{"access_token":"access-2","expires_in":65955}`})

	got, err := client.Refresh(context.Background(), oldToken)

	if err != nil {
		t.Fatalf("Refresh: %v", err)
	}
	if got.AccessToken != "access-2" || got.RefreshToken != "refresh-1" {
		t.Errorf("token = %q, %q, want access-2, refresh-1", got.AccessToken, got.RefreshToken)
	}
}

func refreshRejected(t *testing.T) {
	t.Run("400 and 401 reject the token", func(t *testing.T) {
		for _, status := range []int{http.StatusBadRequest, http.StatusUnauthorized} {
			_, err := garminWithRefresh(t, answer{status, `{}`}).Refresh(context.Background(), oldToken)

			if !errors.Is(err, garmin.ErrUnauthorized) {
				t.Errorf("HTTP %d: error = %v, want ErrUnauthorized", status, err)
			}
		}
	})
	t.Run("429 and 500 are failures without private data", func(t *testing.T) {
		for _, status := range []int{http.StatusTooManyRequests, http.StatusInternalServerError} {
			_, err := garminWithRefresh(t, answer{status, "secret-body"}).Refresh(context.Background(), oldToken)

			assertOtherError(t, http.StatusText(status), err)
			for _, private := range []string{"refresh-1", "secret-body"} {
				if err != nil && strings.Contains(err.Error(), private) {
					t.Errorf("HTTP %d: error %q contains %q", status, err, private)
				}
			}
		}
	})
	t.Run("200 without a usable token is a failure", func(t *testing.T) {
		bodies := map[string]string{
			"no access_token": `{"refresh_token":"refresh-2","expires_in":65955}`,
			"expires_in 0":    `{"access_token":"access-2","refresh_token":"refresh-2","expires_in":0}`,
		}
		for name, body := range bodies {
			_, err := garminWithRefresh(t, answer{http.StatusOK, body}).Refresh(context.Background(), oldToken)

			assertOtherError(t, name, err)
		}
	})
}

// assertOtherError wants a failure that does not send the user to a new login.
func assertOtherError(t *testing.T, name string, err error) {
	t.Helper()
	if err == nil {
		t.Errorf("%s: Refresh returned no error", name)
	}
	if errors.Is(err, garmin.ErrUnauthorized) {
		t.Errorf("%s: error = %v, want one that is not ErrUnauthorized", name, err)
	}
}

// garminWithRefresh answers only the refresh of oldToken, and 404 to every other request.
func garminWithRefresh(t *testing.T, refreshed answer) *garmin.Client {
	t.Helper()
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if !isRefreshOfOldToken(r) {
			http.NotFound(w, r)
			return
		}
		w.Header().Set("Content-Type", "application/json")
		w.WriteHeader(refreshed.status)
		io.WriteString(w, refreshed.body)
	}))
	t.Cleanup(server.Close)
	return &garmin.Client{HTTP: server.Client(), TokenURL: server.URL + tokenPath}
}

func isRefreshOfOldToken(r *http.Request) bool {
	// Basic of "client-1:" - the client identifier with an empty password
	return r.Method == http.MethodPost && r.URL.RequestURI() == tokenPath &&
		r.Header.Get("Authorization") == "Basic Y2xpZW50LTE6" &&
		r.PostFormValue("grant_type") == "refresh_token" &&
		r.PostFormValue("client_id") == "client-1" &&
		r.PostFormValue("refresh_token") == "refresh-1"
}
