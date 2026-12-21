# AY String Obfuscator

A header-only C++17 library for obfuscating selected string literals at compile time and decrypting them temporarily when they are used.

## Overview

AY String Obfuscator makes chosen string literals harder to find during basic static inspection of a compiled binary. It combines compile-time byte transformations with a runtime key layer.

When your code accesses an obfuscated string, the library decrypts it and keeps the instance locked while the access object is alive. When that object is destroyed, the library checks the plaintext and obfuscates the stored bytes again.

This is intended to add friction to casual reverse engineering. It does not provide strong confidentiality and should not be used as a substitute for proper secret management or cryptographic protection.

## Getting started

Add `include/obfuscate.h` to your project and compile with **C++17 or newer**.

```cpp
#include "obfuscate.h"
#include <cstdio>

int main() {
    {
        // Keep the access object alive only while you need the plaintext.
        auto endpoint = OBFUSCATE("/v1/mobile/session");
        std::printf("Endpoint: %s\n", endpoint.get());
    } // The stored bytes are obfuscated again when endpoint leaves scope.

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

### Build with CMake

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

You can also compile the example directly:

```bash
c++ -std=c++17 -Iinclude examples/basic_usage.cpp -pthread -o ay-example
./ay-example
```

Some toolchains require you to link their platform thread library separately.

## How it works

The library uses four stages:

1. **Compile-time preparation.** The `obfuscator` template copies the string literal, pads the byte buffer to an 8-byte boundary, derives per-call-site key material from the supplied constants, and applies a byte transform followed by TEA-CBC. The default macros derive their inputs from source-location information.
2. **Static storage.** Each macro call site has a static `obfuscated_data` instance. The encoded bytes are copied into that instance and mixed with a process-wide runtime key.
3. **Scoped access.** `secure_get()` / `acquire()` creates a move-only RAII access object. It locks the instance mutex, checks the stored checksum, decrypts the bytes, and provides a `const char*` for as long as the access object remains alive.
4. **Re-obfuscation.** When the access object is destroyed, its destructor checks the plaintext hash and obfuscates the bytes again before releasing the lock.

The runtime key is initialized once per process. The implementation combines values from `std::random_device` with clock values and the instance address. It also includes platform-specific debugger checks for Android/Linux and Windows.

## API

| API | Description |
|---|---|
| `OBFUSCATE("literal")` | Obfuscates a string literal using default call-site-derived key material. |
| `OBFUSCATE_KEY("literal", keyA, keyB)` | Uses caller-supplied compile-time key constants. |
| `OBFUSCATE_STRING("literal")` | Alias-style wrapper around the default string macro. |
| `OBFUSCATE_STRING_KEY("literal", keyA, keyB)` | Alias-style wrapper around the keyed macro. |
| `OBFUSCATE_TEMP("literal")` | Currently an alias of `OBFUSCATE`; it does not use a separate temporary-storage mode. |
| `ay::initialize_obfuscator()` | Initializes the process-wide runtime state explicitly. Normal macro use initializes it automatically. |
| `.secure_get()` / `.acquire()` | Creates an RAII access object and provides the decrypted string for its lifetime. |
| `.get()` | Returns the plaintext pointer owned by the active access object. |

Use `.get()` only while its access object is still alive. The returned pointer is not an independent copy. Do not cache it, return it, or pass it to asynchronous work that may continue after the access object is destroyed.

```cpp
void send_request() {
    auto route = OBFUSCATE("/v1/client/ping");
    send_to_native_client(route.get()); // Use the pointer within this scope.
}
```

The access object holds the instance mutex for its entire lifetime. Keep the scope short: do not hold an access object while performing network I/O, waiting on another thread, or doing unrelated work. Accesses through the same macro call site are serialized while an access object is active.

The macros are intended for string literals. They are not an API for encrypting runtime `std::string` values.

## Where to use it

Use the library for selected strings that you want to make less obvious in a binary, such as internal route names, feature identifiers, protocol markers, or non-privileged client-side API identifiers.

Avoid wrapping every UI label, log message, or string in a frequently executed code path. Each access can involve locking, checksum validation, decryption, hash validation, and re-obfuscation. The TEA-CBC pass also performs 32 rounds per 8-byte block.

The impact on binary size and runtime performance depends on how many strings you obfuscate, how often they are accessed, and the target device. Choose strings carefully and benchmark your application in the environments where it will run.

### Client-side secrets

Obfuscation does not make a client-side secret safe. A privileged API key, private token, password, signing key, or backend credential included in an APK or other client binary can still be recovered or observed while the program is running. Keep privileged secrets on a server. For public client keys, use server-side restrictions, quotas, and rotation where available. Treat obfuscation as an additional obstacle, not as protection for a secret.

## Runtime behavior

### Debugger check in release builds

By default, `AY_OBFUSCATE_ABORT_ON_DEBUGGER` is set to `1` when `NDEBUG` is defined and `0` otherwise. In the default release configuration, detecting a debugger during one-time runtime initialization calls `std::abort()`.

This may cause a release build to stop when you try to debug it. To disable the behavior, define the macro before including the header:

```cpp
#define AY_OBFUSCATE_ABORT_ON_DEBUGGER 0
#include "obfuscate.h"
```

You can also pass this compiler definition:

```bash
-DAY_OBFUSCATE_ABORT_ON_DEBUGGER=0
```

Debugger detection is a basic platform check, not a reliable anti-tamper mechanism. On Android/Linux, the implementation reads `TracerPid` from `/proc/self/status`. On Windows, it calls `IsDebuggerPresent()`. Other platforms return `false`.

## Security considerations

- This library performs obfuscation; it does not provide modern authenticated encryption. Its transformations and hashes are implementation details, not a cryptographic security guarantee.
- The default key material comes from source-location inputs. Those inputs are not secret once the binary is available.
- Constants passed to `OBFUSCATE_KEY` are compiled into the program. Passing a value as a template argument does not make it secret.
- The runtime key makes static inspection harder, but someone with sufficient access can inspect the process or capture the plaintext while it is in use.
- CRC32 and the custom keyed hash are integrity checks used by this implementation. They are not replacements for a standard cryptographic MAC.
- The behavior of `std::random_device` depends on the standard library and platform. The fallback seed also uses clock values and an address, so the runtime key should not be described as guaranteed cryptographically secure randomness.
- The debugger check runs only during one-time initialization. It does not continuously monitor the process.
- Keep access scopes short and do not use the returned pointer after its access object has been destroyed.

For confidentiality or authentication, use a well-reviewed cryptographic library together with a key-management approach designed for your platform.

## Build requirements

- C++17 or newer.
- A standard library implementation that provides `<mutex>`, `<random>`, `<atomic>`, `<chrono>`, and `<array>`.
- Windows builds use the Windows API for the optional debugger check.
- Android/Linux builds use `/proc/self/status` for the optional debugger check.

The repository includes a small CMake example and a smoke test. They check basic usage; they are not a security audit or a guarantee of compatibility across all devices.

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

AY String Obfuscator is distributed under the **AY String Obfuscator Attribution License**, available in [`LICENSE`](LICENSE).

You may use, modify, and include the library in your own projects. You may also distribute and monetize applications that use it, including free, paid, ad-supported, and subscription-based applications. You do not need to request separate permission or pay a royalty just because your application uses the library.

There are a few conditions: do not sell the library itself as a standalone product, do not remove its original author and copyright notices, and do not claim that you created the original library. When you redistribute the library or a modified copy, include the license and preserve the required notices. If you distribute an application in binary form without the library's source code, include the required author credit in your third-party notices, acknowledgements, About page, or accompanying documentation. Read [`LICENSE`](LICENSE) for the complete terms.

## Credits

Created by **ridhoae303** — <https://github.com/ridhoae303>.
