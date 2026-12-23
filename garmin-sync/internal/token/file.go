// Package token gives the service the Garmin token kept in a file.
package token

import (
	"encoding/json"
	"fmt"
	"os"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
)

// File is the token file the login command writes.
type File struct {
	Path string
}

// Read errors never quote the file content, because it is the token.
func (f File) Read() (garmin.Token, error) {
	content, err := os.ReadFile(f.Path)
	if err != nil {
		return garmin.Token{}, fmt.Errorf("read token file: %w", err)
	}
	var token garmin.Token
	if err := json.Unmarshal(content, &token); err != nil {
		return garmin.Token{}, fmt.Errorf("token file %s is not a token JSON; log in again", f.Path)
	}
	return token, nil
}
