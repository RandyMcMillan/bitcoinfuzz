# btcd module

Upstream: [btcd](https://github.com/btcsuite/btcd)

For `spec_lock` subsidy inputs, this module calls `blockchain.CalcBlockSubsidy`
with mainnet parameters. Heights above `INT32_MAX` cannot be passed to that API.

## Build

```bash
cd modules/btcd
make
export CXXFLAGS="$CXXFLAGS -DBTCD"
```
