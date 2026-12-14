# MilkManCpp manual

MilkManCpp tests web APIs from the command line.  
You describe your tests in a JSON file,  
MilkManCpp runs them one by one and tells you what passed and what failed.  

Think of it as Postman without the mouse:  
the tests live in a text file you can keep in git,  
run again after every change, and hand to a build server.

This manual starts with a demo you can run in two minutes,  
then explains every part step by step.  
The [README](README.md) has the short reference tables.

## Contents

1. [Try the demo](#1-try-the-demo)
2. [The test file](#2-the-test-file)
3. [Your first test](#3-your-first-test)
4. [Macros: values between dots](#4-macros-values-between-dots)
5. [Checking the answer](#5-checking-the-answer)
6. [Filtering XML and JSON](#6-filtering-xml-and-json)
7. [Sending data](#7-sending-data)
8. [Chaining tests with capture](#8-chaining-tests-with-capture)
9. [One test, many items](#9-one-test-many-items)
10. [Controlling the run](#10-controlling-the-run)
11. [Baselines: save now, compare later](#11-baselines-save-now-compare-later)
12. [Reading the results](#12-reading-the-results)
13. [Login and HTTPS](#13-login-and-https)
14. [MilkManCpp on a build server](#14-milkmancpp-on-a-build-server)
15. [Tips and troubleshooting](#15-tips-and-troubleshooting)
16. [Comparing two servers](#16-comparing-two-servers)
17. [HTML and JSON reports](#17-html-and-json-reports)
18. [Feature index](#18-feature-index)

---

## 1. Try the demo

Build MilkManCpp first, see the [README](README.md#build).  
The demo needs Python 3 (no extra packages).

Start the demo API in one terminal:

```
cd examples
python demo_server.py
```

Run the demo tests in a second terminal:

```
cd examples
../build/milkman demo.json
```

On Windows the program is `..\build\Release\milkman.exe demo.json`.

You will see something like:

```
 Pass  200 OK item 1 is a coffee mug:[] GET:http://localhost:8765/api/items/1 (1 ms) correct
 Fail  200 OK item 1 is a tea pot (fails on purpose):[] GET:http://localhost:8765/api/items/1 (0 ms) ERROR shouldbe, got: Coffee mug
 ...
13 tests: 12 pass, 1 fail, 0 skipped
Log: .../examples/demo20261214-211102.csv
```

One test fails on purpose, so you see what a failure looks like.  
`examples/demo.json` is a short tour of 12 tests, a good first read.

### The full example

`queries_example.json` in the main folder uses **every** feature,  
in 27 tests that pass against the demo server (one is skipped on purpose).  
Each test has a `note` that says what it shows  
and which section of this manual explains it.  
Run it from the main folder, with the demo server still running:

```
build/milkman queries_example.json
```

The demo server (`examples/demo_server.py`) offers:

| call | answer |
|---|---|
| `GET /api/items` | all items, JSON |
| `GET /api/items/<id>` | one item, XML |
| `POST /api/items` | creates an item, the body is its name. 201 + XML + Location header |
| `PUT` / `PATCH /api/items/<id>` | renames the item |
| `DELETE /api/items/<id>` | deletes the item, 204 |
| `HEAD /api/items/<id>` | headers only |
| `GET /api/slow` | answers after 300 ms |
| `POST /api/login` | JSON body with `"pass": "secret"` gives a token |
| `GET /api/whoami` | needs `Authorization: Bearer <token>`, else 401 |

It keeps everything in memory, restart it to start over.  
Every item also has a `modified` time, and  
`python demo_server.py 8766 acceptance` starts a slightly different copy,  
both are there to try out comparing servers (section 16).

---

## 2. The test file

A test file has three parts:

```json
{
  "config": {
    "server": "http://localhost:8765",
    "user": "",
    "pass": ""
  },

  "showcomment": true,
  "comment": [
    "Text shown at the start of the run,",
    "handy as a reminder of how this file works."
  ],

  "tests": [
    { "name": "first test",  "type": "get", "url": "http://localhost:8765/api/items/1" },
    { "name": "second test", "type": "get", "url": "http://localhost:8765/api/items/2" }
  ]
}
```

- **config** holds settings for the whole run: server, login, log file names.  
- **comment** is free text, shown when `showcomment` is true.  
- **tests** is the list of tests, run from top to bottom.  

Without a file name MilkManCpp reads `queries.json`  
from the folder where the program is.  
With a name it reads that file: `milkman mytests.json`.

Option names are always lower case, for easy typing.

### Starting your own file

Copy `queries_example.json` to `queries.json`,  
put your own server in the config and replace the tests.  
Or keep one file per subject: `orders.json`, `items.json`, ...  
and run them with `milkman orders.json`.

### Notes

MilkManCpp ignores any option it does not know.  
Use `"note"` to explain a test to the next person,  
in the config as well as in a test:

```json
{
  "name": "price in euro",
  "note": "Customer ACME is billed in euro since 2025, see ticket 4711.",
  "type": "get",
  "url": ".serverurl./api/prices/ACME",
  "contains": "EUR"
}
```

Watch the spelling of real options:  
a typo like `"expectedstaus"` is ignored too, without a warning.

---

## 3. Your first test

```json
{
  "name": "item 1 exists",
  "type": "get",
  "url": "http://localhost:8765/api/items/1",
  "expectedstatus": 200
}
```

- **name**: what you see on screen and in the log.  
- **type**: the HTTP method: `get` `post` `put` `patch` `delete` `head`.  
- **url**: the address to call.  
- **expectedstatus**: the HTTP status the API must answer.  

When `expectedstatus` is left out, any 2xx status (200, 201, 204, ...) is a pass.  
Use `"expectedstatus": 0` when the status does not matter at all.

Testing that something is *not* there is just as useful:

```json
{ "name": "unknown item gives 404", "type": "get",
  "url": "http://localhost:8765/api/items/999", "expectedstatus": 404 }
```

To see what the API answered, add `"logscreen": true`.  
The response body is then shown on screen and written to the log.

---

## 4. Macros: values between dots

Typing the full server address in every test gets old fast,  
and it makes moving to another server a lot of work.  
So MilkManCpp replaces names written between dots:

```json
"url": ".serverurl./.apiversion./.catalog./items/.testitem."
```

With this config:

```json
"config": {
  "server": "http://pdm6test:8080",
  "apiversion": "v1",
  "catalog": "dhz",
  "testitem": "Validatie_3.009"
}
```

becomes `http://pdm6test:8080/v1/dhz/items/Validatie_3.009`.

Built-in macros:

| macro | value |
|---|---|
| `.serverurl.` | config `server` |
| `.apiversion.` | config `apiversion` |
| `.catalog.` | config `catalog` |
| `.testitem.` | config `testitem`, or the latest `testitem` set by a test |
| `.rundate.` | the moment MilkManCpp started, like `20261214-211102` |
| `.datenow.` | the moment the macro is used |

Your own macros go in `config.variables`:

```json
"variables": { "customer": "ACME", "warehouse": "WH01" }
```

and are used as `.customer.` and `.warehouse.`.

Macros work in urls, bodies, body files, headers, file names  
and in expected values like `shouldbe` and `contains`.  
Section 8 adds macros that are filled in *during* the run.

---

## 5. Checking the answer

A status code alone says little: a 200 with the wrong data is still wrong.  
Add checks to a test, all of them must pass:

| check | passes when |
|---|---|
| `"shouldbe": "text"` | the body is exactly this text |
| `"contains": "text"` | the body contains this text somewhere |
| `"regex": "pattern"` | the body matches this regular expression |
| `"notempty": true` | the body is not empty |
| `"count": 2` | the filter (section 6) found exactly 2 results |
| `"maxms": 500` | the answer came within 500 milliseconds |
| `"headercontains": { "Content-Type": "xml" }` | the header contains this text (not case sensitive) |
| `"comparefile": "file.txt"` | the body equals the file (section 11) |

Example:

```json
{
  "name": "item page is fast and mentions the mug",
  "type": "get",
  "url": ".serverurl./api/items/1",
  "contains": "Coffee mug",
  "maxms": 500,
  "headercontains": { "Content-Type": "xml" }
}
```

When all checks pass the line ends with `correct`.  
When one fails the line ends with an `ERROR` that says which one, and why:

```
 Fail  200 OK item 1 is a tea pot:[] GET:... ERROR shouldbe, got: Coffee mug
```

Checks also work on error answers.  
`"expectedstatus": 404, "contains": "not found"` checks the error text too.

### Regular expressions

`regex` (and `regex:` in capture and ignore, sections 8 and 16) use PCRE2,  
the Perl compatible syntax that PHP, Git and most editors use.  
They work on bodies of any size.

| in the test file | matches |
|---|---|
| `"regex": "\\d+"` | one or more digits |
| `"regex": "[A-Z]{3}"` | three capitals |
| `"regex": "colou?r"` | color or colour |
| `"regex": "(EUR\|USD)"` | EUR or USD |
| `"regex": "^Renamed"` | Renamed at the very start of the body |

Inside the JSON test file every backslash is written twice:  
`"\\d"` in the file is the pattern `\d`.  
All examples in this manual are written as they go in the file.

By default `^` and `$` mean the start and end of the **whole body**,  
and `.` does not match a line break. Change that at the start of the pattern:

| option | effect | example |
|---|---|---|
| `(?m)` | `^` and `$` match at every line | `(?m)^Renamed \\d{8}$` |
| `(?s)` | `.` also matches a line break | `(?s)<item>.*</item>` |
| `(?i)` | not case sensitive | `(?i)coffee mug` |

Options can be combined: `(?mi)^status: ok$`.  
A broken pattern gives a clear error for that test, like  
`ERROR bad regex 'id=(\d+' at position 7: missing closing parenthesis`.

---

## 6. Filtering XML and JSON

A full response is often big, while you care about one value.  
A filter cuts the body down to just that value,  
and the checks from section 5 then look at the filtered result.

### XML: filtered

For XML in the form `<value code="...">...</value>`:

```json
{
  "name": "packaging is cloth",
  "type": "get",
  "url": ".serverurl./.apiversion./.catalog./items/.testitem.",
  "filtered": "pack0032",
  "shouldbe": "CLOTH_OR_FABRIC"
}
```

When the code appears more than once, each result goes on its own line.  
`count` checks how many there are:

```json
"filtered": "tag", "count": 2
```

### JSON: jsonfiltered

For JSON answers, give a *JSON pointer*: the path to the value,  
with `/` between the steps and array positions counted from 0.

For this answer:

```json
{ "data": [ { "id": 1, "name": "Coffee mug" }, { "id": 2, "name": "Tea pot" } ], "total": 2 }
```

| jsonfiltered | result |
|---|---|
| `/total` | `2` |
| `/data/1/name` | `Tea pot` |
| `/data` | two lines, one per element |
| `""` | the whole document |

```json
{ "name": "second item is the tea pot", "type": "get", "url": ".serverurl./api/items",
  "jsonfiltered": "/data/1/name", "shouldbe": "Tea pot" }
```

A filter that finds nothing gives an empty result, not an error.  
Use `notempty` or `count` when the value must be there.

---

## 7. Sending data

### The methods

| type | used for | body |
|---|---|---|
| `get` | read | no |
| `post` | create | required |
| `put` | replace | required |
| `patch` | change a part | required |
| `delete` | remove | optional |
| `head` | like get, but only the status and headers come back | no |

`head` is handy to check that something exists, or to check headers,  
without downloading a big answer:

```json
{ "name": "item 1 exists", "type": "head", "url": ".serverurl./api/items/1",
  "expectedstatus": 200, "headercontains": { "Content-Type": "xml" } }
```

`delete` answers often have no body, `"expectedstatus": 204` (No Content) is common:

```json
{ "name": "delete item", "type": "delete", "url": ".serverurl./api/items/.newid.",
  "expectedstatus": 204 }
```

### Body in the test

```json
{ "name": "rename item 1", "type": "put", "url": ".serverurl./api/items/1",
  "body": "Large coffee mug", "contenttype": "text/plain" }
```

A JSON body inside the JSON test file needs `\"` for every quote:

```json
"body": "{\"user\": \".loginuser.\", \"pass\": \"secret\"}",
"contenttype": "application/json"
```

For bigger JSON bodies a `bodyload` file is easier to read.

### Body from a file

For anything bigger than a line, keep the body in a file:

```json
{ "name": "create order", "type": "post", "url": ".serverurl./api/orders",
  "bodyload": "neworder.xml", "expectedstatus": 201 }
```

Macros are replaced inside the file too,  
so `neworder.xml` can contain `.testitem.` or `.rundate.`.  
Paths are relative to the folder you start MilkManCpp from.

### Content type

The default is `text/xml; charset=utf-8`, as the original C# MilkMan used.  
Change it per test with `contenttype`,  
or for the whole run with `contenttype` in the config:

```json
"contenttype": "application/json"
```

### Headers

Headers for every request go in the config,  
headers for one test go in the test.  
A test header with the same name replaces the config header.

```json
"config": {
  "headers": { "Accept": "text/xml", "X-Environment": "test" }
}
```

```json
{ "name": "json please", "type": "get", "url": ".serverurl./api/items",
  "headers": { "Accept": "application/json" } }
```

---

## 8. Chaining tests with capture

This is where MilkManCpp becomes more than a URL checker.  
A test can **capture** a value from its answer,  
and later tests use it as a macro.

A full life cycle: create, read, change, delete, check it is gone.

```json
{
  "name": "create a new item",
  "type": "post",
  "url": ".serverurl./api/items",
  "bodyload": "newitem.xml",
  "expectedstatus": 201,
  "capture": { "newid": "//value[@code='id']" },
  "stoponfail": true
},
{
  "name": "read it back",
  "type": "get",
  "url": ".serverurl./api/items/.newid.",
  "filtered": "name",
  "contains": "Milk bottle"
},
{
  "name": "rename it",
  "type": "put",
  "url": ".serverurl./api/items/.newid.",
  "body": "Empty bottle",
  "filtered": "name",
  "shouldbe": "Empty bottle"
},
{
  "name": "delete it",
  "type": "delete",
  "url": ".serverurl./api/items/.newid.",
  "expectedstatus": 204
},
{
  "name": "it is gone",
  "type": "get",
  "url": ".serverurl./api/items/.newid.",
  "expectedstatus": 404
}
```

The id the server handed out is unknown when you write the tests,  
`capture` picks it up and `.newid.` passes it on.  
`stoponfail` on the first test stops the run when creating fails,  
because then all the next tests would fail for the wrong reason.

### Where a capture can look

| capture | takes |
|---|---|
| `"//value[@code='id']"` | XML: text of the first matching element (XPath) |
| `"//item/@id"` | XML: value of an attribute (XPath) |
| `"json:/data/0/id"` | JSON: value at this pointer (section 6) |
| `"header:Location"` | a response header |
| `"regex:order (\\d+)"` | regular expression: the part in brackets |

Several captures in one test:

```json
"capture": {
  "newid": "//value[@code='id']",
  "location": "header:Location"
}
```

Captures always look at the full answer, not at the filtered one.  
A capture that finds nothing fails the test with `ERROR capture newid: not found`.

In a backslash-heavy regex, remember JSON needs `\\` for one `\`.

---

## 9. One test, many items

### foreach

Run the same test for a list of items.  
Each item becomes `.testitem.` for one run of the test:

```json
{
  "name": "packaging filled in",
  "type": "get",
  "url": ".serverurl./.apiversion./.catalog./items/.testitem.",
  "foreach": [ "Validatie_3.009", "Validatie_3.010", "Validatie_3.011" ],
  "filtered": "pack0032",
  "notempty": true
}
```

On screen and in the log each run gets the item in its name:  
`packaging filled in [Validatie_3.010]`.  
After the foreach, `.testitem.` is back to what it was.

### testitem

`"testitem": "Other_1.000"` in a test changes `.testitem.`  
for that test **and all tests after it**.  
Handy for a block of tests about another item.

---

## 10. Controlling the run

| option | where | effect |
|---|---|---|
| `"skip": true` | test | do not run, counted as skipped |
| `"stoponfail": true` | test | stop the run when this test fails |
| `"stoponfail": true` | config | stop at the first failure |
| `"wait": 500` | test | wait 500 ms extra after this test |
| `"testdelay": 10` | config | wait between all tests, so the API is not flooded |
| `"verbose": true` | config | show and log every body |
| `"backmeup": true` | config | copy the test file before the run (`queries-backup0.json`, ...) |

### Command line

```
milkman [test file] [options]

  --server url      use another server than config.server
  --compare url     run every test on a second server too (section 16)
  --only pattern    only tests whose name matches, * and ? allowed
  --html file       also write an html report (section 17)
  --json file       also write a json report (section 17)
  --junit file      also write a JUnit report (section 14)
  --verbose         show every body
  --stoponfail      stop at the first failure
  --nocolor         plain text, no colors
```

`--server` makes one test file work on every environment:

```
milkman orders.json --server http://acceptance:8080
milkman orders.json --server http://production:8080 --only "read*"
```

`--only` matches the test name, not case sensitive.  
`--only "*packaging*"` runs every test with packaging in the name.  
Give tests clear names and this becomes very handy.

---

## 11. Baselines: save now, compare later

Some answers are too big to write a `shouldbe` for.  
Save a known good answer once, compare later runs to it.

**Step 1**, save the answer while the system is known to be good:

```json
{ "name": "price list", "type": "get", "url": ".serverurl./api/prices",
  "bodysave": "baseline-prices.txt" }
```

**Step 2**, replace `bodysave` by `comparefile`:

```json
{ "name": "price list unchanged", "type": "get", "url": ".serverurl./api/prices",
  "comparefile": "baseline-prices.txt" }
```

Every later run now fails when the price list changes.  
Combine with a filter to compare only the part that matters.  
Line endings (Windows or Unix) do not count as a difference.

`bodysave` file names accept macros:  
`"bodysave": "prices.rundate..txt"` keeps one file per run.

---

## 12. Reading the results

### Screen

```
 Pass  200 OK item 1 is a coffee mug:[] GET:http://localhost:8765/api/items/1 (1 ms) correct
```

From left to right:

- `Pass` / `Fail` / `Skip`: the result  
- `200 OK`: the status the server answered  
- `item 1 is a coffee mug`: the test name  
- `[]`: the expectedstatus, empty when not given  
- `GET:http://...`: method and url, with macros filled in  
- `(1 ms)`: response time  
- `correct` or `ERROR ...`: the outcome of the checks  

Colors: green status = 2xx, red = 4xx/5xx, yellow = anything else.  
Status `0` means there was no answer at all,  
the reason follows (like `Couldn't connect to server`).

The run ends with a summary:

```
13 tests: 12 pass, 1 fail, 0 skipped
```

### CSV log

Every run writes a CSV file, by default `output<rundate>.csv`  
next to the test file. It opens in Excel.  
Columns:

`result, testitem, name, type, url, status, reason, expected, ms, custom, compare, body`  
When comparing servers each test has two rows, one per server.

The body column is only filled for tests with `logscreen` or when `verbose` is on.  
For Dutch Excel, which expects `;` between columns, set:

```json
"csvseparator": ";"
```

### HTML and JSON

For a report to read in a browser, or to process with a script,  
see section 17.

### Exit code

MilkManCpp ends with the number of failed tests as its exit code,  
plus the number of different answers when comparing servers.  
0 means everything passed.  
255 means the tests could not run (test file missing or broken).  
Scripts and build servers use this to see if the run went well.

---

## 13. Login and HTTPS

### Basic authentication

```json
"config": { "user": "WebApi", "pass": "secret", "company": "api" }
```

is sent as user `api\WebApi`. Without `company` it is just `WebApi`.  
Leave `user` empty when the API needs no login.

### Tokens

APIs with tokens get an `Authorization` header:

```json
"headers": { "Authorization": "Bearer .token." }
```

The token can come from `config.variables`,  
or be captured from a login test earlier in the run:

```json
{ "name": "login", "type": "post", "url": ".serverurl./auth",
  "body": "{\"user\":\"tester\",\"pass\":\"secret\"}", "contenttype": "application/json",
  "capture": { "token": "json:/access_token" }, "stoponfail": true }
```

An `Authorization` header always wins over the basic login.  
Then use the token, and check that the API refuses calls without it:

```json
{ "name": "use the token", "type": "get", "url": ".serverurl./api/whoami",
  "headers": { "Authorization": "Bearer .token." }, "jsonfiltered": "/user", "shouldbe": "tester" },
{ "name": "no token, no entry", "type": "get", "url": ".serverurl./api/whoami",
  "expectedstatus": 401 }
```

This whole flow runs against the demo server, see `queries_example.json`.

### HTTPS

Normal certificates just work.  
For a company certificate authority:

```json
"cafile": "company-ca.pem"
```

For a test server with a self-signed certificate:

```json
"insecure": true
```

This switches off all certificate checks: **test servers only**.

### Keep passwords out of git

A test file with a real password should not end up on GitHub.  
This repository ignores `queries.json`, put your real tests there.  
Share tests as `*_example.json` with the password removed.

---

## 14. MilkManCpp on a build server

Because of the exit code, MilkManCpp works in any pipeline:  
a failing test fails the step.

`--junit` writes a second report in JUnit XML,  
the standard test report format.  
Jenkins, Azure DevOps, GitLab and GitHub Actions show it  
as a test results page, with history per test.

```
milkman api-tests.json --server http://test-server:8080 --junit results.xml
```

Colors are switched off automatically when the output goes to a log.

GitHub Actions example, after the build step:

```yaml
- name: API tests
  run: ./build/milkman tests/api-tests.json --server ${{ vars.TEST_SERVER }} --junit results.xml

- name: Test report
  if: always()
  uses: mikepenz/action-junit-report@v4
  with:
    report_paths: results.xml
```

Azure DevOps:

```yaml
- script: milkman.exe tests\api-tests.json --junit results.xml
  displayName: API tests
- task: PublishTestResults@2
  condition: always()
  inputs:
    testResultsFormat: JUnit
    testResultsFiles: results.xml
```

The report file name can also go in the config:  
`"junit": "junit.rundate..xml"`.

Add `--html report.html` and keep the file as a build artifact:  
anyone can open it later to see what was sent and answered (section 17).

---

## 15. Tips and troubleshooting

**Start small.**  
One test with `"logscreen": true` shows what the API really answers.  
Write the checks after you have seen the answer.

**One subject per test.**  
A test called "price is in euro" that fails says more  
than a test called "check item" that fails.

**Use stoponfail on setup tests.**  
Login and create steps: when they fail, the rest is noise.

**Status 0, `Couldn't connect to server`**  
The server is down, the address or port is wrong, or a firewall blocks it.

**Status 0, SSL certificate problem**  
See section 13, `cafile` or `insecure`.

**`ERROR filtered: response is not xml`**  
The answer was not XML, often an HTML error page.  
Add `"logscreen": true` to see it.

**`ERROR test definition: type must be number`**  
A value in the test has the wrong type, like `"expectedstatus": "200"`.  
Numbers and true/false go without quotes.

**`ERROR post without body or bodyload was used`**  
`post`, `put` and `patch` need `body` or `bodyload`.

**A macro is not replaced**  
Check the dots on both sides, and the spelling.  
Captured macros only exist after the capturing test has run.

**File not found with bodyload, bodysave or comparefile**  
These paths are relative to the folder you start MilkManCpp from,  
not to the folder of the test file.

**A regex does not match a line in the middle of the body**  
`^` and `$` mean start and end of the whole body, start the pattern with `(?m)`.

**A check seems to be ignored**  
Check the spelling of the option, unknown options are skipped silently.

---

## 16. Comparing two servers

`--compare` runs every test on two servers and shows where they answer differently.  
It answers questions like:

- does acceptance behave like test, after the deploy?  
- did the upgrade change any answers?  
- is the new server a real copy of the old one?  

```
milkman items.json --compare http://acceptance:8080
```

The main server is `config.server` (or `--server`), shown as `-`.  
The compare server is shown as `+`.  
Each test runs on both, the checks of section 5 apply on both,  
and then the answers are compared:

```
 Pass  200 OK item 2:[] GET:http://localhost:8765/api/items/2 (0 ms)
 Pass  200 OK item 2:[] GET:http://localhost:8766/api/items/2 (0 ms)
 Diff  - 3:   <value code="name">Tea pot</value>
       + 3:   <value code="name">Tea pot (large)</value>
```

`Same` means both answers are equal, `Diff` lists the lines that differ  
with their line numbers. The status code is compared too.  
The summary adds `Compared: 5 same, 2 different`.

### Try it

```
cd examples
python demo_server.py
python demo_server.py 8766 acceptance
../build/milkman compare.json --html compare.html
```

(the two servers each in their own terminal)

### What counts as different

XML and JSON answers are read and written out again in a fixed layout  
before comparing, so spaces, line breaks and indenting do not count.  
Other answers are compared as plain text.

When a test has `filtered` or `jsonfiltered`,  
only the filtered result is compared.  
That is the easiest way to compare just what matters.

### Ignore what always differs

Some values are never the same on two servers:  
timestamps, generated ids, server names.  
`ignore` replaces them by `*` on both sides before comparing.

For every test, in the config:

```json
"ignore": [ "//value[@code='modified']", "json:/data/*/modified" ]
```

For one test, added to the config ones:

```json
"ignore": [ "//value[@code='id']", "//item/@id" ]
```

| ignore | removes |
|---|---|
| `//value[@code='modified']` | XML elements (XPath) |
| `//item/@id` | XML attributes (XPath) |
| `json:/meta/created` | a JSON value (pointer, section 6) |
| `json:/data/*/modified` | `*` matches every element of an array, or every member of an object |
| `regex:\d{4}-\d{2}-\d{2}` | every match of a regular expression |

### Leave a test out

`"compare": false` still runs the test on both servers with all its checks,  
but does not compare the answers. Handy for a login, whose token always differs.

### Each server keeps its own values

Captures (section 8) are kept per server.  
When both servers create an item, one may hand out id 101 and the other 501,  
the next tests then read 101 on the first and 501 on the second server.  
Ignore the id itself in the comparison, as in the example above.

### Different login on the compare server

By default the compare server gets the same login as the main server.  
Set another one, and optionally the server itself, in the config:

```json
"compare": {
  "server": "http://acceptance:8080",
  "user": "WebApi",
  "pass": "other-password",
  "company": "api"
}
```

With `compare.server` set, every run compares,  
leave it empty and use `--compare` to choose per run.

### Careful with changes

Tests that create, change or delete data do that on **both** servers.  
Compare against production only with read-only tests,  
for example with `--only "read*"` and clear test names.

### In a pipeline

Every difference counts in the exit code, like a failed test,  
and the JUnit report gets an extra `[same answer]` test case per test.

---

## 17. HTML and JSON reports

### HTML

```
milkman items.json --html report.html
```

One file, no extra files or internet needed, opens in any browser.  
It shows:

- the totals: tests, pass, fail, skipped (and same / different when comparing)  
- buttons to show only failed, passed, skipped or different tests  
- a search box on test names  
- per test, click to open: what was sent (url, headers, body),  
  what came back (status, time, headers, body, filtered result),  
  the reasons it failed, and when comparing both servers side by side  
  with the differing lines in red and green  

It follows the light or dark setting of your computer.  
Send it to a colleague, attach it to a ticket, or keep it as a build artifact.

### JSON

```
milkman items.json --json report.json
```

The same information for scripts and other tools:

```json
{
  "tool": "MilkManCpp",
  "version": "2.0",
  "started": "2026-12-14T21:30:01",
  "server": "http://localhost:8765",
  "summary": { "tests": 28, "pass": 27, "fail": 0, "skipped": 1 },
  "tests": [
    {
      "name": "basic get with expected status",
      "result": "pass",
      "status": 200,
      "ms": 3,
      "failures": [],
      "request": { "method": "get", "url": "...", "headers": [], "body": "" },
      "response": { "status": 200, "headers": [ ... ], "body": "...", "filtered": "..." }
    }
  ]
}
```

When comparing, the summary has `same` and `different`,  
and each test a `compare` part with the result, the differences  
and the run on the compare server.

### File names in the config

```json
"htmlreport": "report.rundate..html",
"jsonreport": "report.rundate..json"
```

Like the CSV log, these are written next to the test file.  
A name on the command line wins over the config.

### What is in a report

Values of `Authorization`, `Proxy-Authorization`, `Cookie` and `Set-Cookie`  
headers are replaced by `****`, so a token does not leak.  
Bodies are cut at 100 KB.

Request bodies are shown as they were sent.  
A login body with a password ends up in the report,  
so think before sharing a report of such a run.

---

## 18. Feature index

Every option, where it is explained,  
and which test in `queries_example.json` shows it.

### Config

| option | section | meaning |
|---|---|---|
| `server` `apiversion` `catalog` `testitem` | 4 | values for the built-in macros |
| `variables` | 4 | your own macros |
| `user` `pass` `company` | 13 | basic login |
| `headers` | 7 | headers for every request |
| `contenttype` | 7 | default body type |
| `verbose` | 10 | show and log every body |
| `testdelay` | 10 | ms between tests |
| `stoponfail` | 10 | stop at the first failure |
| `backmeup` | 10 | copy the test file before the run |
| `output` `csvseparator` | 12 | CSV log name and column separator |
| `junit` | 14 | JUnit report name |
| `cafile` `insecure` | 13 | HTTPS certificates |
| `compare` | 16 | compare server and its login |
| `ignore` | 16 | parts left out of every comparison |
| `htmlreport` `jsonreport` | 17 | report file names |
| `note` | 2 | free text, ignored |

### Tests

| option | section | example test |
|---|---|---|
| `name` `type` `url` | 3 | basic get with expected status |
| `expectedstatus` | 3 | unknown item gives 404 with an error text |
| `expectedstatus: 0` | 3 | any status is fine |
| `logscreen` | 3 | basic get with expected status |
| macros from `variables` | 4 | own variable in the url |
| `.datenow.` | 4 | put with an inline body and the time |
| `contains` `regex` `notempty` `headercontains` | 5 | several checks on one answer |
| `maxms` | 5 | response time limit |
| `shouldbe` | 5 | xml filter with exact value |
| `filtered` | 6 | xml filter with exact value |
| `count` | 6 | xml filter with count |
| `jsonfiltered` | 6 | json filter on one value, json filter on an array |
| `head` | 7 | head asks only for the headers |
| `body` `contenttype` | 7 | login and capture the token |
| `bodyload` | 7 | create an item from a body file |
| `put` `patch` `delete` | 7 | put with an inline body..., patch, delete the item |
| `headers` | 7, 13 | use the token |
| `capture` json | 8 | login and capture the token |
| `capture` xpath, attribute, header, regex | 8 | create an item from a body file |
| captured macro in a url | 8 | read the new item via the Location header |
| captured macro in a check | 8 | captured values agree |
| `stoponfail` | 8, 10 | login and capture the token |
| `foreach` | 9 | same test for several items |
| `testitem` | 9 | switch to another test item |
| `skip` | 10 | skipped test |
| `wait` | 10 | delete the item |
| `bodysave` | 11 | save a baseline |
| `comparefile` | 11 | compare with the baseline |
| `compare: false` | 16 | login and capture the token |
| `ignore` | 16 | create an item from a body file |
| `note` | 2 | every test |

### Command line

| option | section |
|---|---|
| `--server` `--only` `--verbose` `--stoponfail` `--nocolor` | 10 |
| `--compare` | 16 |
| `--html` `--json` | 17 |
| `--junit` | 14 |
| exit code | 12 |
