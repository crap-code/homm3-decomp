// The parts of libnx that src/Platform/Switch/Profile.cpp uses, with users that
// the test profile.cpp sets.
#ifndef HOMM3_TEST_SWITCH_H
#define HOMM3_TEST_SWITCH_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "fixed_ints.h"

typedef std::uint64_t u64;
typedef std::uint32_t u32;
typedef std::int32_t s32;
typedef u32 Result;

#define R_FAILED(result) ((result) != 0)

#define ACC_USER_LIST_SIZE 8
enum AccountServiceType { AccountServiceType_Application = 0 };
struct AccountUid {
    u64 uid[2];
};
struct AccountProfile {};
struct AccountUserData {};
struct AccountProfileBase {
    AccountUid uid;
    u64 lastEditTimestamp;
    char nickname[0x20];
};
struct PselUserSelectionSettings {
    AccountUid invalid_uid_list[ACC_USER_LIST_SIZE];
};

struct FakeUsers {
    // Before the start the console asked for this one, or nobody.
    AccountUid preselected = {};
    s32 count = 0;
    AccountUid all[ACC_USER_LIST_SIZE] = {};
    // In the system's window; nobody closes it.
    AccountUid chosen = {};
    i32 asked = 0;
    std::string nickname;
    bool works = true;
    i32 open = 0;  // services and profiles
};
extern FakeUsers g_users;

inline Result accountInitialize(AccountServiceType)
{
    g_users.open += g_users.works;
    return g_users.works ? 0 : 1;
}
inline void accountExit() { --g_users.open; }
inline bool accountUidIsValid(const AccountUid* user) { return user->uid[0] != 0 || user->uid[1] != 0; }
inline Result accountGetPreselectedUser(AccountUid* user)
{
    *user = g_users.preselected;
    return accountUidIsValid(user) ? 0 : 1;
}
inline Result accountListAllUsers(AccountUid* users, s32 most, s32* count)
{
    *count = g_users.count < most ? g_users.count : most;
    for (s32 i = 0; i < *count; ++i)
        users[i] = g_users.all[i];
    return 0;
}
inline Result accountGetProfile(AccountProfile*, AccountUid)
{
    ++g_users.open;
    return 0;
}
inline Result accountProfileGet(AccountProfile*, AccountUserData*, AccountProfileBase* base)
{
    std::memcpy(base->nickname, g_users.nickname.data(),
                g_users.nickname.size() < sizeof(base->nickname) ? g_users.nickname.size() : sizeof(base->nickname));
    return 0;
}
inline void accountProfileClose(AccountProfile*) { --g_users.open; }
inline Result pselShowUserSelector(AccountUid* user, const PselUserSelectionSettings*)
{
    ++g_users.asked;
    *user = g_users.chosen;
    return accountUidIsValid(user) ? 0 : 1;
}

#endif
