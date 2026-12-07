# Tariff Bill Compare

Replay the same electricity meter readings against several time-of-use plans.
Compare exact subtotals and fixed fees, see which plan is cheapest over the
observed period, and spot missing time before trusting the result. Runs entirely
offline, without dependencies beyond a C++17 compiler and standard library.

## Run the demo

```sh
make
./tariff 240 examples/meter.csv examples/flat.csv examples/peak.csv
make test
```

The demo has three hours of readings with UTC+04:00: one hour falls in the
expensive window and uses most of the electricity. The flat plan costs 0.42
currency units versus 0.67 for the time-of-use plan.

## Use your own readings

- Meter columns: `utc_start_minute,duration_minutes,wh`. The first column is
  whole minutes since 1970-01-01 00:00 UTC; durations are 1–1440 minutes;
  energy is nonnegative integer watt-hours for the interval, not a cumulative
  counter. Rows may be unsorted. Gaps are reported, not billed or interpolated.
- Tariff files start with `plan,NAME,FIXED_MICRO_CURRENCY`, followed by
  `local_start_minute,local_end_minute,micro_per_kwh` and the rate bands.
  Bands are half-open and must cover 0–1440 exactly once. Names use ASCII
  letters, digits, hyphens or underscores. One currency unit is 1,000,000
  micro-currency units; use the same currency for every plan. The fixed fee is
  charged once, so match it to the period covered by your readings.
- The first argument is a fixed UTC offset in minutes (e.g. `240` for UTC+04:00).
  The same bands repeat daily. Use an interval export with finer granularity
  if a reading spans different rates; the tool rejects that input rather
  than quietly assuming uniform usage. Same-rate crossings are exact;
  their band totals are attributed to the band in which the reading starts.
- Input is plain comma-separated text, without CSV quoting. Empty lines and
  lines beginning with `#` are ignored.

There is no DST, weekend/holiday scheduling, tax, tier, demand charge, or
utility-specific rounding. The totals are exact for the rates entered, not a
promise of the amount on an actual bill. For variable UTC offsets, use
separate fixed-offset segments and handle the period fee only once.
