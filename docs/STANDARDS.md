# Standards and sources

| What | Source | How it is used |
|---|---|---|
| Minimum Set of Data, ASN.1 module | ETSI `MSDASN1Module`, from forge.etsi.org `ITS/ECall_HLAP`, commit a95731b4 | Encoded in `core/src/codec.c`; decoded independently with asn1tools in `psap/msd.py` |
| Additional data (speed change, impact location) | Euro NCAP Technical Bulletin PC 201, object id 8.1 | `bx_oad_encode`, checked against the bulletin's example |
| Call setup and data transport | RFC 8147 | `core/src/sip.c`, `psap/sip.py` |
| Injury estimate | Kononen, Flannagan and Wang, Accident Analysis and Prevention 43 (2011) 112-122, Table 3 | `core/src/crash.c`; bands at 5% and 20% |
| NG eCall dates, vehicles | Regulation (EU) 2024/1180 and 2025/1871 | README |
| NG eCall date, emergency call centres | Regulation (EU) 2024/1084: centres already in service from 1 January 2026 ([Interoperable Europe](https://interoperable-europe.ec.europa.eu/collection/rolling-plan-ict-standardisation/ecall-rp-2026)) | README |
| Global road deaths | WHO fact sheet, about 1.16 million a year ([WHO](https://www.who.int/news-room/fact-sheets/detail/road-traffic-injuries)) | README |

**Limits.** The implementation covers the parts of these documents the project uses. It is not a conformance claim
and has not been tested against a conformance suite. The injury estimate uses United States crash data and omits the
age and sex terms, which a car does not know.
