# Network: how the game talks to the server

> **Can you read the bodies?** The game compresses and encrypts them
> before it sends them.
>
> - **2.47:** the loader gives you the readable text (JSON).
> - **2.50 and 2.55:** only the answers (`on_network_received`), as they are
>   really sent, so unreadable data. `on_network_sent` returns `false`: the
>   loader cannot read the requests there yet. The answers are readable only
>   when the game's encryption is turned off (the `no_encryption_1`
>   **and** `no_encryption_2` settings of the `patcher` mod, for a server that
>   does not use encryption).
>
> A mod must accept both: check that the body starts with `{` before you read
> it as JSON. The endpoint can be read in every case.

chusanApp.exe talks to the game server over **plain WinHTTP** (Windows API,
confirmed via its import table — no separate process, no custom transport).
The loader already hooks `WinHttpWriteData` / `WinHttpReadData` /
`WinHttpOpenRequest` for you: subscribe with `on_network_sent` /
`on_network_received` and you get every request/response body plus the
endpoint path (e.g. `/SDHD/202/UpsertUserAll`). These hooks are
version-independent (they hook stable Windows API exports, not game code).

## Request architecture

All requests are JSON built with **boost::property_tree**
(`json_parser::write_json_internal` — the binary literally contains the
Jenkins path `E:\jenkins_work\trunk\v2_50\ilib\extlibs\boost\...`).

Every API funnels through one generic sender:

```
FUN_009a4980(client, apiNameW, bodyStdString, 0, 2)   // 2.50 RVA 0x009a4980
```

It takes the body as a plain `std::string` **before any
compression/encryption** — the single best observation point for all
outbound requests if you need more than the WinHTTP layer gives you.

APIs self-register in a descriptor table: `{typeinfo, destructor, flags,
id}` next to a UTF-16 name string. Example (2.50): `"UpsertUserAllApi"` at
`0x018f3d38`, descriptor at `0x018f3d58` = `{0x01a0fa4c, dtor 0x0045fb82, 0,
id 0x2b}`. Every endpoint is listed the same way — walk the string table to
enumerate them all.

## Known API endpoints (from binary strings, non-exhaustive)

```
UpsertClientUploadApi  GameLoginApi        CreateTokenApi      GetUserDataApi
GetUserOptionApi       GetUserActivityApi  GetUserCharacterApi GetUserItemApi
GetUserMusicApi        GetUserRecentRatingApi                 GetUserChargeApi
GetUserCourseApi       GetUserDuelApi      GetUserCMissionListApi
GetUserTeamApi         GetUserLoginBonusApi GetUserMapAreaApi  GetUserNetBattleDataApi
GetUserFavoriteItemApi GetUserUCApi        GetUserLVApi        UpsertUserAllApi
GameLogoutApi          RemoveTokenApi      GetGameSettingApi   GetGameIdlistApi
GetGameEventApi        GetGameMapAreaConditionApi             GetGameCourseLevelApi
GetGameUCConditionApi  GetGameLVConditionOpenApi              GetGameLVConditionUnlockApi
UpsertClientBookkeepingApi  UpsertClientErrorApi  UpsertClientTestmodeApi
UpsertClientSettingApi      UpsertClientDevelopApi            GetUserPreviewApi
GetGameRankingApi      GetUserRegionApi    GetGameChargeApi   UpsertUserChargelogApi
```

Progression/unlocks (crews, songs, decorations) go through the **Map Area**
system: `GetUserMapAreaApi`, `GetGameMapAreaConditionApi`.

## UpsertUserAll — the credit-end save (2.50)

The big "save everything" request, sent once at credit end:

```
FUN_009a2a30(client, userData, param_2)              // 0x009a2a30 — the send
  ├─ FUN_009f5130(&json, client+0x60, client+0x64, userData, param_2)
  │    ├─ gate FUN_012057d0(client+0x60, client+0x64)
  │    │    non-zero return → ALL data collection skipped (empty payload!)
  │    ├─ ~40 collectors, one per list
  │    └─ FUN_009e57f0 → FUN_009e7ba0 (userId/segaIdAuthKey/upsertUserAll)
  │         └─ FUN_009e66d0 — the 39-list payload (1116 insns, 209 calls)
  ├─ FUN_009f47f0() → L"UpsertUserAllApi"
  └─ FUN_009a4980(client, apiName, json, 0, 2)       // generic send
```

Request object layout: `+0x00 userId`, `+0x08 segaIdAuthKey`,
`+0x20 upsertUserAll` (the whole payload).

The 39 payload lists:

```
userData               userPlaylogList        userMusicDetailList
userCharacterList      userItemList           userGameOption
userCourseList         userMapAreaList        userDuelList
userChargeList         userEmoneyList         userActivityList
userLoginBonusList     userMateList           userFavoriteMusicList
userRatingBaseList     userRatingBaseHotList  userRatingBaseNextList
userRatingBaseNewList  userRatingBaseNewNextList
userRecentRatingList   userNetBattlelogList   userNetBattleData
userOverPowerList      userUnlockChallengeList
userLinkedVerseList    userCMissionList       userTeamPoint
userVoteList           userGardenPlaylogList
isNewItemList          isNewCharacterList     isNewMusicDetailList
isNewCourseList        isNewMapAreaList       isNewMateList
isNewDuelList          isNewLinkedVerseList   isNewCMissionList
isNewUnlockChallengeList
```

`userPlaylogList` is the per-track play history (see GAMEPLAY.md for the
57-field per-entry layout).

### Forcing an upload (the "ImmediateSave" pattern)

`FUN_009a2a30` is `__thiscall`: capture `this` (ECX) with a mid-hook the
first time it fires naturally, plus its `userData`/`param_2` arguments, then
re-invoke it whenever you want an upload (e.g. after each track). **Beware
the skip-gate** `FUN_012057d0(client+0x60, client+0x64)`: if it returns
non-zero at the moment you call, the payload is collected as empty — check
or bypass it first.

On the triggering side, the credit-end decision calls through a flat
dispatch table of ~32 function pointers at `0x018B4E80` (2.47 numbering —
**not** a vtable, no RTTI) via a computed index, which is why plain xrefs
don't find the trigger. Look near the loader's known end-of-track hook
region for the gating branch.

## Open questions / not yet researched

- The credit-end trigger: the computed-index call into the dispatch table,
  or the `ShouldEndCredit()`-style gate — needed for a clean
  upload-after-every-track patch.
- Response schema (the docs above cover the request side).
- Map Area progression internals (`GetUserMapAreaApi` flow).
