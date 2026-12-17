// The board: what people asked for, by votes.
import { html } from "../http.js";
import { page } from "./layout.js";

export function boardPage() {
  return page({
    title: "Bugs and ideas",
    body: html`<h1>Bugs and ideas</h1>
<p class="sub">Tell us what broke or what you want. Vote for what should come next, and follow it to the release.</p>
<a class="btn pri full" href="/board/new">Post a bug or idea</a>`,
  });
}
