# MilkManCpp

Console API tester, a small Postman for the command line.  
Write your API tests in a JSON file, run them, get pass/fail per test.  
Builds on Windows, Linux and macOS.

MilkManCpp is the cross-platform C++ successor of my original C# tool MilkMan.  
Test files of the C# version still run unchanged.

```json
{
  "name": "item is packed in cloth",
  "type": "get",
  "url": ".serverurl./v1/items/.testitem.",
  "expectedstatus": 200,
  "filtered": "pack0032",
  "shouldbe": "CLOTH_OR_FABRIC",
  "maxms": 500
}
```

```
 Pass  200 OK item is packed in cloth:[200] GET:http://test:8080/v1/items/A1 (12 ms) correct

1 tests: 1 pass, 0 fail, 0 skipped
```

- GET, POST, PUT, PATCH, DELETE, HEAD with headers and bodies  
- Checks on status, exact value, text, regex, count, response time, headers  
- XML (XPath) and JSON filters  
- Chain tests: capture an id from one answer, use it in the next request  
- Run a test for a list of items, baseline compare, skip, stop on fail  
- **Compare two servers**: run every test on both, see exactly which answers differ  
- HTML report (one file, open in a browser), JSON report, JUnit XML, CSV log  
- Exit code for build pipelines  

Comparing two servers, in the html report:

![MilkManCpp html report comparing two servers](docs/html-report.png)

**New here? Read the [manual](MANUAL.md),** it starts with a demo  
(`examples/`) you can run in two minutes without a real API.  
`queries_example.json` shows every feature, each test with a note,  
copy it to `queries.json` to start your own tests.

## Build

Dependencies: libcurl, nlohmann/json, pugixml, PCRE2 (10.38 or newer).  
nlohmann/json, pugixml and PCRE2 are downloaded by CMake if not installed.  
libcurl has to be installed.

Linux:

```
sudo apt install build-essential cmake libcurl4-openssl-dev libpcre2-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

macOS:

```
brew install cmake curl pcre2
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Windows (Visual Studio + vcpkg):

```
vcpkg install curl nlohmann-json pugixml pcre2 --triplet x64-windows
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
```

Use the `x64-windows-static` triplet for a single exe without DLLs.

## Run

```
milkman [queries file] [options]

  queries file      default: queries.json next to the executable
  --server url      overrides config.server (same tests, other environment)
  --compare url     run every test on a second server too, report differences
  --only pattern    only tests whose name matches, * and ? allowed
  --html file       also write an html report
  --json file       also write a json report
  --junit file      also write a JUnit XML report
  --verbose         show every response body
  --stoponfail      stop at the first failing test
  --nocolor         plain text (automatic when output is redirected)
```

Exit code: failed tests + different answers (max 254), 0 = all passed.  
255 = could not run (queries file missing or invalid).  
So a build pipeline or scheduled task can fail on it.

CSV log, JUnit report and backups go next to the queries file.  
`bodyload`, `bodysave` and `comparefile` paths are relative  
to the current folder, same as the C# version.

## Macros

Write a name between dots, it is replaced in urls, bodies,  
headers, file names and expected values:

`.serverurl.` `.apiversion.` `.catalog.` `.testitem.`  
`.rundate.` (start of the run) `.datenow.` (this moment)  
plus every name in `config.variables`  
plus every value captured by an earlier test.

## Config

| key | meaning |
|---|---|
| server, apiversion, catalog, testitem | macro values |
| user, pass, company | basic auth as `company\user`, leave user empty for no basic auth |
| verbose | show/log every body |
| output | CSV file name, default `output.rundate..csv` |
| csvseparator | default `,` use `;` for Dutch Excel |
| junit | JUnit XML file name, optional |
| htmlreport, jsonreport | html / json report file names, optional |
| compare | `{ "server", "user", "pass", "company" }` second server for comparing, login defaults to the main one |
| ignore | parts left out when comparing servers: xpath, `json:/a/*/b`, `regex:...` |
| testdelay | ms between tests |
| backmeup | copy the queries file before the run |
| stoponfail | stop at the first failing test |
| headers | `{ "name": "value" }` sent with every request |
| variables | `{ "name": "value" }` extra macros |
| contenttype | default body type, `text/xml; charset=utf-8` |
| cafile | own CA certificate file for https |
| insecure | true = do not check https certificates (test servers only) |

## Test options

Request:

| key | meaning |
|---|---|
| name | shown on screen and in the reports |
| type | get post put patch delete head |
| url | with macros |
| body | request body written in the test, with macros |
| bodyload | request body from a file, macros are replaced in it |
| contenttype | body type for this test |
| headers | `{ "name": "value" }` for this test, replaces a global header with the same name |
| testitem | sets `.testitem.` for this and all next tests |
| foreach | `["item1","item2"]` runs the test once per item as `.testitem.` |
| wait | extra ms after this test |
| skip | true = do not run, counted as skipped |
| stoponfail | stop the run when this test fails |
| logscreen | show/log the body of this test |
| bodysave | write the (filtered) body to a file |

Filters (the result is what the checks below look at):

| key | meaning |
|---|---|
| filtered | xml: every `<value code="...">`, one per line |
| jsonfiltered | json pointer like `/data/0/name`, an array gives one line per element |

Captures, for chaining tests:

```
"capture": {
  "newid": "//value[@code='id']",
  "attrid": "//item/@id",
  "total": "json:/total",
  "loc": "header:Location",
  "num": "regex:id=(\\d+)"
}
```

A captured value is used in later tests as `.newid.` etc.  
Captures look at the full response, not the filtered one.

Checks (all given checks must pass):

| key | passes when |
|---|---|
| expectedstatus | status equals, 0 = any status. Not given: any 2xx |
| shouldbe | body equals exactly |
| contains | body contains the text |
| regex | body matches the regular expression |
| notempty | body is not empty |
| count | number of filter results (needs filtered or jsonfiltered) |
| comparefile | body equals the file (baseline from an earlier bodysave) |
| maxms | response time at most this many ms |
| headercontains | `{ "Content-Type": "xml" }` header contains text, case insensitive |

Compare mode (with `--compare` or `config.compare.server`):

| key | meaning |
|---|---|
| compare | false = run on both servers but do not compare the answers |
| ignore | extra parts to leave out of the comparison for this test |

## Differences with the C# version

- No `expectedstatus` now means "any 2xx is fine" instead of always Fail.  
- Pass/Fail in the CSV is written after all checks (it used to be written before `shouldbe`).  
- The CSV has a header row and quoted fields, so commas and newlines in a body are safe.  
- Server down, DNS or timeout gives status 0 with the reason, instead of a crash.  
- Non-xml body with `filtered`, missing `bodyload` file, wrong value types  
  in a test: an `ERROR` line for that test, the run goes on.  
- Checks like `shouldbe` also work on error responses (for example a 404 body).  

## License

Copyright (C) 2026 Peter Boos  
MilkManCpp is free software under the [GNU General Public License v3.0 or later](LICENSE).

You may use it for anything, also inside companies and build pipelines.  
Your test files and reports are your own, the license does not cover them.  
If you distribute a changed version of MilkManCpp,  
its source has to be published under the same license.

Libraries used, each under its own permissive license:  
libcurl (curl license), nlohmann/json (MIT), pugixml (MIT), PCRE2 (BSD).
