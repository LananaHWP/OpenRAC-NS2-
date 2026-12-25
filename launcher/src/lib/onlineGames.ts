// The games with online play of their own (core/src/online.rs). They share the player's profile,
// friends and clan; an invitation and a friend's status name the game they are in.
import type { GameView } from "./api";

/** Up Your Arsenal first: an invitation or a status without a game is from before Deadlocked. */
export const ONLINE_GAMES = ["rac3", "rac4"] as const;

export type OnlineGame = (typeof ONLINE_GAMES)[number];

const TITLES: Record<OnlineGame, string> = { rac3: "Up Your Arsenal", rac4: "Deadlocked" };

export function isOnlineGame(game: string | null | undefined): game is OnlineGame {
  return ONLINE_GAMES.some((one) => one === game);
}

export function onlineTitle(game: OnlineGame): string {
  return TITLES[game];
}

/** The online games that can be played: one held back (`unready` in its game.json) is not named. */
export function offeredOnline(games: readonly GameView[]): OnlineGame[] {
  return ONLINE_GAMES.filter((id) =>
    games.some(
      (game) =>
        game.id === id &&
        game.versions.some((v) =>
          v.actions.some((one) => one.id === "play" && one.state !== "planned"),
        ),
    ),
  );
}

/** Where an invitation leads: "host:port", the room code when it has one, and the game. */
export function invitedTo(text: string): { place: string; game: OnlineGame | null } {
  const plain = /^(?:[0-9a-f]{2})+$/iu.test(text)
    ? text.replace(/../gu, (byte) => String.fromCharCode(Number.parseInt(byte, 16)))
    : text;
  const words = plain.split(" ").filter(Boolean);
  const last = words.at(-1);

  if (isOnlineGame(last)) return { place: words.slice(0, -1).join(" "), game: last };

  return { place: words.join(" "), game: words.length > 1 ? "rac3" : null };
}
