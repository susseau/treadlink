// Package login takes the user through the Garmin login page in a browser on this computer.
package login

import (
	"context"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/url"
	"time"
)

const (
	ssoURL            = "https://sso.garmin.com/sso"
	readHeaderTimeout = 10 * time.Second
	// Enough to deliver the last page; a browser may keep a spare connection open for longer
	shutdownTimeout = 2 * time.Second
)

// Ticket passes the address of the Garmin login page to open and waits until the browser comes
// back with a ticket. serviceURL is the return address the ticket was issued for. The end of ctx
// is the time limit of the login; an error of open ends the login at once.
func Ticket(ctx context.Context, open func(url string) error) (ticket, serviceURL string, err error) {
	listener, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		return "", "", fmt.Errorf("listen for the end of the login: %w", err)
	}
	tickets := make(chan string, 1)
	server := &http.Server{Handler: returnHandler(tickets), ReadHeaderTimeout: readHeaderTimeout}
	failed := make(chan error, 1)
	go func() { failed <- server.Serve(listener) }()
	defer stop(server)

	serviceURL = "http://" + listener.Addr().String()
	if err := open(signInURL(serviceURL)); err != nil {
		return "", "", fmt.Errorf("open the login page: %w", err)
	}
	select {
	case ticket := <-tickets:
		return ticket, serviceURL, nil
	case err := <-failed:
		return "", "", fmt.Errorf("wait for the end of the login: %w", err)
	case <-ctx.Done():
		return "", "", errors.New("no login within the time limit")
	}
}

// returnHandler passes on the first ticket. A browser also asks for other things, such as an icon.
func returnHandler(tickets chan<- string) http.Handler {
	mux := http.NewServeMux()
	mux.HandleFunc("GET /{$}", func(w http.ResponseWriter, r *http.Request) {
		ticket := r.URL.Query().Get("ticket")
		if ticket == "" {
			http.NotFound(w, r)
			return
		}
		io.WriteString(w, "Login finished, you can close this tab.\n")
		select {
		case tickets <- ticket:
		default: // the browser repeated the request
		}
	})
	return mux
}

func signInURL(serviceURL string) string {
	parameters := url.Values{
		"service":                         {serviceURL},
		"source":                          {serviceURL},
		"redirectAfterAccountLoginUrl":    {serviceURL},
		"redirectAfterAccountCreationUrl": {serviceURL},
		"gauthHost":                       {ssoURL},
	}
	return ssoURL + "/signin?" + parameters.Encode()
}

// stop lets the browser receive the last page, then closes what is left.
func stop(server *http.Server) {
	deadline, cancel := context.WithTimeout(context.Background(), shutdownTimeout)
	defer cancel()
	if server.Shutdown(deadline) != nil {
		server.Close()
	}
}
