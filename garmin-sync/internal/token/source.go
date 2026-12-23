package token

import (
	"context"
	"log"
)

// Source hands out the access token for Garmin requests.
type Source struct {
	file File
}

func NewSource(file File) *Source {
	return &Source{file: file}
}

// Access reads the file on every call, so a new login works without a restart.
func (s *Source) Access(ctx context.Context) (string, error) {
	token, err := s.file.Read()
	if err != nil {
		return "", err
	}
	return token.AccessToken, nil
}

// LoginRequired reads the file on every call and does not ask Garmin.
func (s *Source) LoginRequired() bool {
	if _, err := s.file.Read(); err != nil {
		log.Printf("token state: %v", err)
		return true
	}
	return false
}
