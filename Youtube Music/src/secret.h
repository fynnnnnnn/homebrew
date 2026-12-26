#pragma once
// Random numbers, and texts encrypted with a key that only exists on this console (AES-256-GCM, key from its OpenPSID).
// This makes a copied file useless on its own. It does not stop other payloads: they can ask for the same id.
#include <cstddef>
#include <string>
bool random_bytes(void *out, size_t n);
bool secret_is_sealed(const std::string &text);
std::string secret_seal(const std::string &plain);          // empty: not possible here
bool secret_open(const std::string &sealed, std::string *plain); // false: other console, or changed
