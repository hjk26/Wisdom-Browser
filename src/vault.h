#pragma once
#include <string>
#include <vector>
namespace W {
struct Cred { std::string origin, user, pass; };
// Passwords live in the system keyring (GNOME Keyring / KWallet via Secret Service), never in Wisdom's files.
bool vaultAvailable();
bool vaultSave(const std::string& origin, const std::string& user, const std::string& pass);
std::vector<Cred> vaultFor(const std::string& origin);          // with passwords
std::vector<Cred> vaultAll();                                    // without passwords (pass empty)
std::string vaultPassword(const std::string& origin, const std::string& user);
void vaultRemove(const std::string& origin, const std::string& user);
}
