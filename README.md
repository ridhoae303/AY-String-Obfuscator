# AY String Obfuscator

**A header-only C++17 string-literal obfuscator with compile-time transforms and scoped runtime decryption.**

> Small header, heavy lifting. Use it where a string actually matters — not on every random label in your app.

## What's this?

AY String Obfuscator is a single-header C++ utility for making selected string literals harder to spot during basic static inspection of a binary.

It combines compile-time byte transformations with a runtime key layer. When a string is accessed, the library decrypts it while holding a mutex. When the access object goes out of scope, the string is encrypted again.

It's meant to add friction to casual reverse engineering. It is **not** a cryptographic vault, a secret manager, or a replacement for server-side key management.

## Quick start

Drop `include/obfuscate.h` into your project and compile as **C++17 or newer**.

```cpp
#include "obfuscate.h"
#include <cstdio>

int main() {
    {
        // Keep the access object alive only for as long as you need the plaintext.
        auto endpoint = OBFUSCATE("/v1/mobile/session");
        std::printf("Endpoint: %s\n", endpoint.get());
    } // The access object is destroyed here; the stored bytes are encrypted again.

    {
        auto feature_id = OBFUSCATE_KEY(
            "mobile-feature-check",
            0x13579BDF2468ACE0ULL,
            0x0FEDCBA987654321ULL
        );
        std::printf("Feature: %s\n", feature_id.get());
    }

    return 0;
}
```

### CMake

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Or compile the example directly:

```bash
c++ -std=c++17 -Iinclude examples/basic_usage.cpp -pthread -o ay-example
./ay-example
```

On toolchains where threading is provided through a separate system library, link the platform's thread library as well.

## How it works

The flow is intentionally layered:

1. **Compile-time preparation** — the `obfuscator` template copies the literal, pads the byte buffer to an 8-byte boundary, derives per-call-site key material from the supplied constants (the default macros use source location information), and applies the byte transform followed by TEA-CBC.
2. **Static storage** — the macro creates a static `obfuscated_data` instance for that call site. The encoded bytes are copied into that instance and mixed with a process-wide runtime key.
3. **Checked access** — `secure_get()` / `acquire()` returns a move-only RAII `access` object. It locks the instance mutex, checks the stored checksum, decrypts the bytes, and exposes a `const char*` while the access object is alive.
4. **Re-obfuscation** — when the `access` object leaves scope, its destructor verifies the plaintext hash and encrypts the bytes again before releasing the lock.

The runtime key is initialized once per process. The implementation mixes clock values and the instance address with values from `std::random_device`; it also has platform-specific debugger detection on Android/Linux and Windows.

## Available macros and calls

| API | What it does |
|---|---|
| `OBFUSCATE("literal")` | Obfuscates a string literal using default call-site-derived key material. |
| `OBFUSCATE_KEY("literal", keyA, keyB)` | Uses caller-supplied compile-time key constants. |
| `OBFUSCATE_STRING("literal")` | Alias-style wrapper around the default string macro. |
| `OBFUSCATE_STRING_KEY("literal", keyA, keyB)` | Alias-style wrapper around the keyed macro. |
| `OBFUSCATE_TEMP("literal")` | Currently an alias of `OBFUSCATE`; it does not create a different temporary-storage mode. |
| `ay::initialize_obfuscator()` | Explicitly initializes the process-wide runtime state. Normal macro use initializes it automatically. |
| `.secure_get()` / `.acquire()` | Creates an RAII access object and exposes the decrypted string for its lifetime. |
| `.get()` | Returns the plaintext pointer owned by the active access object. |

Use `.get()` while the access object is still alive. The returned pointer is **not** a standalone copy and must not be cached, returned, or handed to asynchronous work that can outlive the access object.

```cpp
void send_request() {
    auto route = OBFUSCATE("/v1/client/ping");
    send_to_native_client(route.get()); // Use it inside this scope.
}
```

The access object holds the mutex for its lifetime. Keep the scope short; don't hold an access object while doing network I/O, waiting on another thread, or performing unrelated work. Calls through the same macro call site are serialized while an access object is alive.

The macros are designed for **string literals**. They are not a runtime `std::string` encryption API.

## Use it selectively (seriously)

This thing is intentionally heavy compared with keeping a normal string literal around. Every access can involve locking, checksum validation, decryption, hash validation, and re-encryption. The TEA-CBC pass also does 32 rounds per 8-byte block.

Use it in sensitive parts of an application and reserve it for strings you actually want to make harder to find — for example internal route names, feature identifiers, protocol markers, or non-privileged client-side API identifiers. Don't wrap every UI label, log message, or string used in a hot loop. That just burns CPU for very little gain.

**Performance is the integrator's responsibility:** obfuscating every string can increase binary size and runtime overhead, including CPU and memory usage. The actual impact depends on how often strings are accessed, how many strings are wrapped, and the target device. Choose carefully and benchmark your own application. The author (`ridhoae303`) is not responsible for an application becoming larger, slower, or heavier because the Library was used excessively or integrated incorrectly; see the [License](LICENSE).

**API-key reality check:** obfuscation does not make a client-side secret safe. A privileged API key, private token, password, signing key, or backend credential shipped inside an APK can still be recovered or observed at runtime. Keep real secrets server-side. For public client keys, apply server-side restrictions, quotas, and rotation; treat obfuscation only as an extra speed bump.

## Important runtime behavior

### Debugger check in release builds

By default, `AY_OBFUSCATE_ABORT_ON_DEBUGGER` is set to `1` when `NDEBUG` is defined and `0` otherwise. In that default release configuration, detecting a debugger during the one-time runtime initialization calls `std::abort()`.

That can look like an unexplained crash when debugging a release build. To disable this behavior, define the macro **before** including the header:

```cpp
#define AY_OBFUSCATE_ABORT_ON_DEBUGGER 0
#include "obfuscate.h"
```

Or pass this compiler definition:

```bash
-DAY_OBFUSCATE_ABORT_ON_DEBUGGER=0
```

Debugger detection is a basic platform check, not a reliable anti-tamper boundary. On Android/Linux it reads `TracerPid` from `/proc/self/status`; on Windows it calls `IsDebuggerPresent()`. Other platforms return `false` in this implementation.

## Security notes — read this before shipping

- This is **obfuscation**, not modern authenticated encryption. The transformations and hashes in this header are custom implementation details; don't treat them as a cryptographic security guarantee.
- The default key material is derived from source-location inputs. Those inputs are not secret once the binary is available.
- `OBFUSCATE_KEY` constants are compiled into the program. A custom key does not become secret just because it is passed as a template argument.
- The runtime key raises the effort needed for static inspection, but a determined analyst can inspect the process or capture plaintext while it is being used.
- CRC32 and the custom keyed hash are integrity checks for this implementation; they are not a substitute for a standard cryptographic MAC.
- `std::random_device` behavior depends on the standard library and platform. The fallback seed also mixes clock values and an address, so this should not be described as a guaranteed cryptographically secure random key.
- The library's debugger check runs only during one-time initialization. It does not continuously monitor the process.
- Keep access scopes short and avoid using the returned pointer after the access object is destroyed.

If you need actual confidentiality or authentication, use a well-reviewed cryptographic library and a key-management design suited to your platform. Don't roll your own crypto around this header.

## Build requirements

- C++17 or newer.
- A standard library implementation that provides `<mutex>`, `<random>`, `<atomic>`, `<chrono>`, and `<array>`.
- Windows builds use the Windows API for the optional debugger check.
- Android/Linux builds use `/proc/self/status` for the optional debugger check.

The repository includes a small CMake example and a smoke test. They are sanity checks for expected usage; they are not a formal security audit or a cross-device compatibility certification.

## Repository layout

```text
.
├── include/
│   └── obfuscate.h
├── examples/
│   └── basic_usage.cpp
├── tests/
│   └── smoke.cpp
├── CMakeLists.txt
├── LICENSE
├── README.md
└── .gitignore
```

## License

This project uses the custom **AY String Obfuscator Attribution License** in [`LICENSE`](LICENSE). It is not an OSI-approved open-source license.

You may use, modify, and integrate the Library into your own projects. You may also publish and monetize applications that include it — including free apps, paid apps, and commercial products — without asking for separate permission or paying a royalty to `ridhoae303`.

The restrictions are straightforward: **do not sell the Library itself as a standalone product, do not remove its original author/copyright credit, and do not claim that you created the original Library.** When redistributing the Library itself, keep its notices and include the license. Binary applications that include it must provide the author credit in their third-party notices, About page, or accompanying documentation. See [`LICENSE`](LICENSE) for the full terms.

## Credits

Created by **ridhoae303** — <https://github.com/ridhoae303>.
