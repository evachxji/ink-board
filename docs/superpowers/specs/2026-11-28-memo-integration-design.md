# Memo integration design

- Keep the reference `self.memo.add/list/done/clear` MCP tools and NVS
  `memo/items` JSON format: at most 10 items, each with `t` and `c` strings.
- GPIO18 keeps the full network refresh and toggles the right column between
  both Kimi accounts and all memo items. Memo mutations select the memo view and
  refresh it immediately; background Kimi updates never force a view switch.
- The right column shows every item (maximum 10), one clipped line per item in
  insertion order, with `HH:MM content` or `· content`. Empty state is
  `暂无待办`. The left dashboard, chat bar and default Kimi view are unchanged.
- Host-test memo validation, capacity, JSON round trips, deletion, right-mode
  toggling, all-ten-rows rendering and preservation of the left dashboard.
- NVS load happens before the first real render. Mutations persist before the
  display refresh. Physical KEY behavior, AI MCP calls and RLCD output require
  separate device verification.
