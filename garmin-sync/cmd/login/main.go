// The login command signs in to Garmin in the browser and prints the token as JSON. Standard
// output holds only the token, because tools/garmin/login.sh sends it to the NAS.
package main

import (
	"context"
	"encoding/json"
	"log"
	"os"
	"os/exec"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
	"github.com/susseau/treadlink/garmin-sync/internal/login"
)

const (
	loginTimeout    = 10 * time.Minute
	exchangeTimeout = 30 * time.Second
)

func main() {
	log.SetFlags(0)
	log.SetPrefix("login: ")
	token, err := signIn(context.Background())
	if err != nil {
		log.Fatal(err)
	}
	if err := json.NewEncoder(os.Stdout).Encode(token); err != nil {
		log.Fatalf("print token: %v", err)
	}
}

func signIn(ctx context.Context) (garmin.Token, error) {
	loginLimit, cancelLogin := context.WithTimeout(ctx, loginTimeout)
	defer cancelLogin()
	ticket, serviceURL, err := login.Ticket(loginLimit, openInBrowser)
	if err != nil {
		return garmin.Token{}, err
	}
	exchangeLimit, cancelExchange := context.WithTimeout(ctx, exchangeTimeout)
	defer cancelExchange()
	return garmin.NewClient().Exchange(exchangeLimit, ticket, serviceURL)
}

// openInBrowser never fails: the user can open the printed address by hand.
func openInBrowser(address string) error {
	log.Printf("sign in to Garmin in the browser; if it does not open, go to:\n%s", address)
	browser := exec.Command("xdg-open", address)
	// xdg-open may run until the browser closes
	go func() {
		if err := browser.Run(); err != nil {
			log.Printf("cannot open the browser: %v", err)
		}
	}()
	return nil
}
