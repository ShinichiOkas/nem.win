// js-api §8.1: nem.mac の docs/examples/hanoi-by-gemma4.js を 1 バイトも変えずに読み、最後まで動く
TT.eq("load hanoi", TT.call("load-file", {path: "{examples}/hanoi-by-gemma4.js"}), "ok");
TT.eq("load hanoi twice", TT.call("load-file", {path: "{examples}/hanoi-by-gemma4.js"}), "ok");
TT.buffer("editing.js", "my work");
nem.gotoChar(3);
TT.eq("returns at once", nem.call("hanoi", {args: {disks: 2}}), null);
TT.eq("switched to *Hanoi*", nem.bufferName(), "*Hanoi*");
nem.call("switch-to-buffer", {name: "editing.js"});
//@sleep 2600
TT.eq("finished message", TT.echo(), "Hanoi finished in 3 steps.");
TT.eq("did not disturb the current buffer", [nem.bufferName(), nem.bufferString(), nem.point()], ["editing.js", "my work", 3]);
TT.ok("final picture", TT.call("buffer-lines", {buffer: "*Hanoi*"}).length > 40, TT.call("buffer-lines", {buffer: "*Hanoi*"}));
