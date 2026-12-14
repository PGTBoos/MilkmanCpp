# MilkManCpp

**API tests as plain JSON files.  
One small native binary. No GUI, no account, no runtime to install.**

You write what to call and what you expect back.  
MilkManCpp runs it, tells you what passed, and why something failed.  
Your tests live in git next to your code, readable in any review.  
And it can do something most API testers can't:  
run the same tests on two servers and show you exactly where they differ.

Runs on Windows, Linux and macOS.

![MilkManCpp html report: two servers compared, the differing line in red and green](docs/html-report.png)

## A quick look

```json
{
  "config": { "server": "http://localhost:8765" },
  "tests": [
    { "name": "log in", "type": "post", "url": ".serverurl./api/login",
      "body": "{\"user\": \"tester\", \"pass\": \"secret\"}", "contenttype": "application/json",
      "capture": { "token": "json:/access_token" }, "stoponfail": true },

    { "name": "the token works", "type": "get", "url": ".serverurl./api/whoami",
      "headers": { "Authorization": "Bearer .token." },
      "jsonfiltered": "/user", "shouldbe": "tester" },

    { "name": "create an item", "type": "post", "url": ".serverurl./api/items",
      "body": "Milk bottle", "contenttype": "text/plain", "expectedstatus": 201,
      "capture": { "id": "//value[@code='id']" } },

    { "name": "read it back, fast", "type": "get", "url": ".serverurl./api/items/.id.",
      "filtered": "name", "shouldbe": "Milk bottle", "maxms": 200 }
  ]
}
```

```
 Pass  200 OK log in:[] POST:http://localhost:8765/api/login (4 ms)
 Pass  200 OK the token works:[] GET:http://localhost:8765/api/whoami (0 ms) correct
 Pass  201 Created create an item:[201] POST:http://localhost:8765/api/items (0 ms)
 Pass  200 OK read it back, fast:[] GET:http://localhost:8765/api/items/101 (0 ms) correct

4 tests: 4 pass, 0 fail, 0 skipped
```

A login, a token passed on, an item created, its new id passed on,  
a JSON check, an XML check and a response time limit.  
Four tests, no code. This is `examples/quicklook.json`, it runs against the demo server.

## Why you might like it

- **Tests are data, not scripts.**  
  JSON that any editor validates, any reviewer can read,  
  and any script can generate.  
- **Chain real scenarios.**  
  Capture a token, an id or a header from one answer,  
  use it in the next request: create, read, change, delete, check it is gone.  
- **XML and JSON are both first class.**  
  XPath and JSON pointer filters, checks on exact values, text, regex,  
  counts, headers and response time.  
- **Compare two servers.**  
  Does acceptance answer like test after the deploy?  
  Did the upgrade change anything? One flag tells you, line by line.  
- **Made for pipelines.**  
  The exit code is the number of problems,  
  with JUnit XML for Jenkins, Azure DevOps, GitLab and GitHub Actions.  
- **Reports people actually open.**  
  One self-contained HTML file with every request and answer,  
  plus JSON and CSV for your own tooling.  
- **Small and fast.**  
  A single C++ executable on libcurl.  
  No Node.js, Python or JVM needed on the test machine.

## Compare two servers

```
milkman items.json --compare http://acceptance:8080
```

Every test runs on both servers.  
Formatting does not count, timestamps and generated ids can be ignored,  
and every real difference shows up with its line, on screen:

```
 Pass  200 OK item 2:[] GET:http://localhost:8765/api/items/2 (0 ms)
 Pass  200 OK item 2:[] GET:http://localhost:8766/api/items/2 (0 ms)
 Diff  - 3:   <value code="name">Tea pot</value>
       + 3:   <value code="name">Tea pot (large)</value>
```

and side by side in the html report, as in the screenshot at the top.

## Try it in two minutes

You need a C++17 compiler, CMake, libcurl (see [Build](#build))  
and Python 3 for the demo API. Clone this repository, then:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build

python examples/demo_server.py          # in a second terminal
build/milkman queries_example.json --html report.html
```

On Windows the program is `build\Release\milkman.exe`.  
`queries_example.json` uses every feature in 27 small tests,  
each with a note on what it shows. Copy it to `queries.json` to start your own.

## Build

Needs libcurl. nlohmann/json, pugixml and PCRE2 are used when installed,  
otherwise CMake downloads them.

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

## Usage

```
milkman [test file] [options]

  test file         default: queries.json next to the executable
  --server url      run against another server than in the file
  --compare url     run every test on a second server too, report the differences
  --only pattern    only tests whose name matches, * and ? allowed
  --html file       write an html report
  --json file       write a json report
  --junit file      write a JUnit XML report
  --verbose         show every response body
  --stoponfail      stop at the first failing test
  --nocolor         plain text (automatic when output is redirected)
```

Exit code: failed tests plus different answers, 0 means all good.

## Documentation

The [manual](MANUAL.md) takes you from a first test to chained scenarios,  
server comparisons and build pipelines, with an example for every option.  
Looking for one option? The [feature index](MANUAL.md#18-feature-index) lists them all.

## License

Copyright (C) 2026 Peter Boos  
MilkManCpp is free software under the [GNU General Public License v3.0 or later](LICENSE).

Use it for anything, also inside companies and build pipelines.  
Your test files and reports are your own, the license does not cover them.  
If you distribute a changed version of MilkManCpp,  
its source has to be published under the same license.

Libraries used, each under its own permissive license:  
libcurl (curl license), nlohmann/json (MIT), pugixml (MIT), PCRE2 (BSD).
