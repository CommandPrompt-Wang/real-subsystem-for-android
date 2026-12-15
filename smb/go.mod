module rs4a-smb-probe

go 1.26

require github.com/sonroyaalmerol/go-smb-server v0.2.1-0.20260715123731-d07dc723a292

require (
	golang.org/x/crypto v0.54.0 // indirect
	golang.org/x/sys v0.47.0 // indirect
)

replace github.com/sonroyaalmerol/go-smb-server => ./server-dep
