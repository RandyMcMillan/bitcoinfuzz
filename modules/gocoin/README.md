# gocoin module

Upstream: [gocoin](https://github.com/piotrnar/gocoin)

[gocoin](https://github.com/piotrnar/gocoin) is a full Bitcoin node
implementation written in Go.

## Build

```bash
cd modules/gocoin
make
export CXXFLAGS="$CXXFLAGS -DGOCOIN"
```

## Notes

For `spec_lock` subsidy inputs, this module calls `btc.GetBlockReward` for
heights through `UINT32_MAX`. The `spec_lock_gocoin` Compose service runs it
separately from btcd to avoid initializing two embedded Go runtimes together.
