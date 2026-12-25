import { describe, expect, it } from "vitest";

import type { GameView } from "./api";
import { invitedTo, isOnlineGame, offeredOnline } from "./onlineGames";

const game = (id: string, state: string) =>
  ({ id, versions: [{ actions: [{ id: "play", state }] }] }) as unknown as GameView;

describe("the online games", () => {
  it("offers only those that can be played", () => {
    expect(offeredOnline([game("rac1", "ready"), game("rac3", "ready")])).toEqual(["rac3"]);
    expect(offeredOnline([game("rac4", "planned"), game("rac3", "ready")])).toEqual(["rac3"]);
    expect(offeredOnline([game("rac4", "ready"), game("rac3", "ready")])).toEqual(["rac3", "rac4"]);
    expect(isOnlineGame("rac1")).toBe(false);
  });

  it("reads the game an invitation leads to", () => {
    const hex = (text: string) =>
      text.replace(/./gu, (one) => one.charCodeAt(0).toString(16).padStart(2, "0"));

    expect(invitedTo(hex("[::1]:7770 ABC234 rac4"))).toEqual({
      place: "[::1]:7770 ABC234",
      game: "rac4",
    });
    expect(invitedTo("game.test:7770 rac4")).toEqual({ place: "game.test:7770", game: "rac4" });
    // A room without a game is from before Deadlocked, a server alone may be for either.
    expect(invitedTo(hex("game.test:7770 ABC234")).game).toBe("rac3");
    expect(invitedTo("game.test:7770")).toEqual({ place: "game.test:7770", game: null });
  });
});
