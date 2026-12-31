# The speed of MicroRTI for C++

What the "Speed" section of the README sums up: all the measures of 0.2.0, and how they were made.

## The RTI inside the process

Two federates, MicroRTI for C++ 0.2.0, MicroRTI for C++ 0.1.0 and the Rust client 0.8.4, on an Apple M1 with macOS 27.
The columns with a unit are medians of the 9 runs of the first series.

| `HLA_IMMEDIATE` | C++ | C++ 0.1.0 | Rust, new value | ratio | lowest to highest | ratio, second series | lowest to highest | Rust, shared value |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Round trip, 16 octets (µs) | 17.2 | 19.0 | 11.7 | 1.22 | 0.73 to 1.62 | 1.21 | 0.69 to 1.98 | 15.3 |
| Round trip, 1 KiB (µs) | 13.1 | 14.8 | 10.6 | 1.22 | 0.81 to 1.75 | 1.21 | 0.79 to 1.49 | 10.3 |
| Round trip, 64 KiB (µs) | 18.0 | 19.9 | 17.2 | 1.04 | 0.92 to 1.07 | 1.05 | 0.88 to 1.27 | 10.4 |
| Round trip, 1 MB (µs) | 66.0 | 67.8 | 67.3 | 0.98 | 0.89 to 1.06 | 0.97 | 0.88 to 1.08 | 11.8 |
| Interactions, 16 octets (per s) | 289 000 | 210 000 | 266 000 | 1.07 | 0.74 to 1.30 | 1.04 | 0.73 to 1.18 | 295 000 |
| Interactions, 1 KiB (per s) | 229 000 | 183 000 | 244 000 | 0.98 | 0.71 to 1.17 | 0.73 | 0.68 to 0.97 | 274 000 |
| Interactions, 64 KiB (per s) | 139 000 | 115 000 | 155 000 | 0.90 | 0.84 to 1.05 | 0.87 | 0.81 to 1.04 | 324 000 |
| Interactions, 1 MB (per s) | 41 000 | 41 500 | 41 300 | 0.99 | 0.85 to 1.06 | 1.00 | 0.92 to 1.11 | 268 000 |
| Round trip, 10 attributes (µs) | 20.2 | 24.7 | 17.3 | 1.15 | 0.84 to 1.38 | 1.15 | 0.93 to 1.36 | 15.9 |
| Updates, 10 attributes (per s) | 150 000 | 111 000 | 167 000 | 0.91 | 0.69 to 1.01 | 0.88 | 0.78 to 0.94 | 208 000 |
| Round trip, 100 attributes (µs) | 84.3 | 115 | 81.1 | 1.04 | 0.99 to 1.12 | 1.08 | 0.99 to 1.13 | 74.7 |
| Updates, 100 attributes (per s) | 26 200 | 20 700 | 27 200 | 0.96 | 0.89 to 0.98 | 0.94 | 0.82 to 0.97 | 32 400 |
| Time step (µs) | 22.9 | 26.0 | 19.6 | 1.14 | 0.97 to 1.32 | 1.15 | 1.03 to 1.33 | |
| Time step with a message (µs) | 41.4 | 43.4 | 36.5 | 1.17 | 1.08 to 1.33 | 1.16 | 1.08 to 1.22 | |

| `HLA_EVOKED` | C++ | C++ 0.1.0 | Rust, new value | ratio | lowest to highest | ratio, second series | lowest to highest | Rust, shared value |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Round trip, 16 octets (µs) | 10.5 | 13.0 | 9.4 | 1.24 | 0.81 to 1.47 | 1.06 | 0.79 to 1.51 | 7.9 |
| Round trip, 1 KiB (µs) | 9.2 | 11.0 | 9.5 | 1.07 | 0.80 to 1.60 | 0.98 | 0.79 to 1.38 | 9.3 |
| Round trip, 64 KiB (µs) | 23.4 | 23.0 | 19.7 | 1.16 | 0.68 to 1.77 | 1.14 | 0.65 to 1.68 | 15.7 |
| Round trip, 1 MB (µs) | 85.7 | 71.0 | 67.5 | 1.27 | 0.65 to 1.46 | 1.02 | 0.66 to 1.43 | 17.6 |
| Interactions, 16 octets (per s) | 286 000 | 243 000 | 304 000 | 0.90 | 0.81 to 1.01 | 0.85 | 0.75 to 1.10 | 313 000 |
| Interactions, 1 KiB (per s) | 258 000 | 221 000 | 287 000 | 0.96 | 0.85 to 1.06 | 0.86 | 0.79 to 0.93 | 325 000 |
| Interactions, 64 KiB (per s) | 119 000 | 88 300 | 112 000 | 0.99 | 0.61 to 1.23 | 0.92 | 0.65 to 1.39 | 221 000 |
| Interactions, 1 MB (per s) | 25 900 | 25 500 | 24 400 | 1.05 | 0.65 to 1.35 | 1.34 | 0.91 to 1.59 | 111 000 |
| Round trip, 10 attributes (µs) | 17.5 | 22.3 | 15.3 | 1.18 | 0.74 to 1.60 | 1.12 | 0.76 to 1.43 | 13.7 |
| Updates, 10 attributes (per s) | 195 000 | 138 000 | 217 000 | 0.90 | 0.72 to 1.01 | 0.96 | 0.72 to 1.20 | 251 000 |
| Round trip, 100 attributes (µs) | 77.8 | 104 | 76.2 | 1.03 | 0.99 to 1.08 | 1.06 | 1.01 to 1.08 | 66.4 |
| Updates, 100 attributes (per s) | 29 100 | 21 100 | 32 200 | 0.85 | 0.76 to 1.07 | 0.88 | 0.77 to 0.88 | 33 800 |
| Time step (µs) | 11.6 | 12.3 | 9.8 | 1.17 | 1.15 to 1.25 | 1.18 | 1.15 to 1.26 | |
| Time step with a message (µs) | 21.7 | 24.0 | 17.7 | 1.22 | 1.11 to 1.30 | 1.27 | 1.16 to 1.34 | |

* **Rust, new value**: the federate makes a new value for each message, as a C++ federate does.
* **Rust, shared value**: it sends the same buffer again, or sends back the one it has received. The Rust client never
  copies those. The C++ interface has each value copied when it is sent, so no C++ federate can do the same.
* **ratio**: C++ to "Rust, new value". It is taken in each run, and the median of the nine is given, with the lowest
  and the highest: it is not the ratio of the two columns. For a duration less is better, for a number per second more.

## How it was measured

* Two programs that do the same, one in C++ and one in Rust, compiled for release; the C++ one is linked to the shared
  libraries. Each run has a process, an RTI and a federation of its own. They are not in this repository.
* A *round trip* is an interaction, or an update, that the other federate answers from its callback. A run gives the
  median of 3000 (1000 with 64 KiB, 200 with 1 MB; 2000 with 10 attributes, 1000 with 100), after a warm-up that is not
  counted.
* *Interactions* and *updates* are those that arrive in a second when one federate sends without waiting: 50 000
  interactions (4000 with 64 KiB, 300 with 1 MB), 2000 updates of 10 attributes, 1000 of 100. An attribute has 16
  octets.
* A *time step* goes from the Time Advance Request of a federate to its grant, with what it sends before: the median of
  5000 steps of two federates, or of 3000 when each also sends a message in each step. Counted as steps per second, the
  same runs gave C++ 0.78 to 0.88 times those of Rust.
* The programs run by turns, and the one that begins changes with each run: what the machine does beside them falls on
  all. A ratio compares two programs in the same run only.
* What would be accepted was written before the first measure, and has not changed: a median of the ratios of at most
  1.3 for a round trip or a time step, of at least 0.7 for a number per second. The 28 measures of the two tables are
  within it, in both series. That both sides are to make one copy for each value sent, answers included, was settled
  after a first prototype of this version, and before these measures.
* The federate that answers makes the fewest copies its interface allows: one for each value sent, on both sides. When
  it is written in the way that comes naturally, the C++ one copies what it has received to send it back and the Rust
  one does not. A round trip then takes, with the first series and the second, so many times that of Rust:

  | | 64 KiB | 1 MB |
  | --- | ---: | ---: |
  | `HLA_IMMEDIATE` | 1.40, 1.36 | 2.92, 2.95 |
  | `HLA_EVOKED` | 1.50, 1.26 | 2.78, 2.64 |

  Five of the 28 measures of the first series are then beyond the limits, and three of the second: those of this table
  above 1.3, and in the first series the round trip of 10 attributes with `HLA_EVOKED` (1.32).

## What the figures do not tell

* **They vary.** The first version measured against itself, in the same way, gave medians from 0.94 to 1.17: a smaller
  difference from 1 tells nothing. From one series to the other the ratio of one measure moved further than that: from
  0.98 to 0.73 for interactions of 1 KiB with `HLA_IMMEDIATE`, from 1.27 to 1.02 for the round trip of 1 MB with
  `HLA_EVOKED`. In 14 of the 28 measures of the first series, and in 12 of the second, at least one of the 9 runs is
  beyond the limits that the median keeps.
* **There are two series, and no more.** The first one was to decide, whatever a second would give. The second was made
  an hour and a half later with the same programs, and was to be published in any case. During the first one, nine
  servers left from an earlier trial were still running, idle (19 s of processor time in all, in 2 h 40 min); during
  the second one, none was.
* A short round trip takes one of two durations, on both sides, from one run to the next: with 16 octets and
  `HLA_IMMEDIATE` around 13 or 17 µs in C++, 10.5 or 15.5 µs in Rust.
* **The ratios published with 0.1.0** were to "Rust, shared value". They do not compare with these; the column "C++
  0.1.0" does. That version is built on the Rust client 0.8.3 and this one on 0.8.4: a part of the difference between
  the two may come from there.

## Over the network

The same measures over `tcp` and `tls`, without the time steps, with the server of MicroRTI 0.8.4 on the same machine,
medians of 5 runs, both callback models: 48 ratios to "Rust, new value". The worst ones are 1.09 for the round trips
and 0.96 for the numbers per second.
