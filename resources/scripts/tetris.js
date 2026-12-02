(function () {
  // このファイルは nem の M-x ai (ollama の gemma4:31b-cloud) が作成した

  const COLS = 10;
  const ROWS = 20;
  const COLORS = {
    I: "#00cccc", O: "#b0b000", T: "#a020c0",
    S: "#00cc00", Z: "#cc0000", J: "#4040ff", L: "#cc8000"
  };
  const SHAPES = {
    I: [[1, 1, 1, 1]],
    O: [[1, 1], [1, 1]],
    T: [[0, 1, 0], [1, 1, 1]],
    S: [[0, 1, 1], [1, 1, 0]],
    Z: [[1, 1, 0], [0, 1, 1]],
    J: [[1, 0, 0], [1, 1, 1]],
    L: [[0, 0, 1], [1, 1, 1]]
  };
  const TYPES = Object.keys(SHAPES);

  let gameTimer = null;
  let gameState = {
    board: [],
    curr: null,
    next: null,
    score: 0,
    lines: 0,
    level: 1,
    paused: false,
    over: false,
    quit: false,
    buffer: "*Tetris*"
  };

  function createBoard() {
    return Array.from({ length: ROWS }, () => Array(COLS).fill(0));
  }

  function rotate(matrix) {
    const N = matrix.length;
    const M = matrix[0].length;
    const res = Array.from({ length: M }, () => Array(N).fill(0));
    for (let y = 0; y < N; y++) {
      for (let x = 0; x < M; x++) {
        res[x][N - 1 - y] = matrix[y][x];
      }
    }
    return res;
  }

  function collide(board, piece, ox, oy) {
    if (!piece) return true;
    for (let y = 0; y < piece.shape.length; y++) {
      for (let x = 0; x < piece.shape[y].length; x++) {
        if (piece.shape[y][x]) {
          const nx = ox + x;
          const ny = oy + y;
          if (nx < 0 || nx >= COLS || ny >= ROWS || (ny >= 0 && board[ny][nx])) {
            return true;
          }
        }
      }
    }
    return false;
  }

  function merge(board, piece, ox, oy) {
    for (let y = 0; y < piece.shape.length; y++) {
      for (let x = 0; x < piece.shape[y].length; x++) {
        if (piece.shape[y][x]) {
          if (oy + y >= 0) board[oy + y][ox + x] = piece.type;
        }
      }
    }
  }

  function clearLines(board) {
    let count = 0;
    for (let y = ROWS - 1; y >= 0; y--) {
      if (board[y].every(cell => cell !== 0)) {
        board.splice(y, 1);
        board.unshift(Array(COLS).fill(0));
        count++;
        y++;
      }
    }
    return count;
  }

  function spawn() {
    const type = gameState.next || TYPES[Math.floor(Math.random() * TYPES.length)];
    gameState.next = TYPES[Math.floor(Math.random() * TYPES.length)];
    const shape = SHAPES[type];
    gameState.curr = {
      type,
      shape,
      x: Math.floor((COLS - shape[0].length) / 2),
      y: 0
    };
    if (collide(gameState.board, gameState.curr, gameState.curr.x, gameState.curr.y)) {
      gameState.over = true;
    }
  }

  function draw() {
    const buffers = nem.call("buffer-list");
    if (!buffers.some(b => b.name === gameState.buffer)) return;

    let text = "  Tetris - Level: " + gameState.level + " Score: " + gameState.score + " Lines: " + gameState.lines + "\n";
    text += "=".repeat(COLS * 2 + 2) + "\n";
    
    const boardCopy = (gameState.board.length ? gameState.board : createBoard()).map(row => [...row]);
    if (gameState.curr) {
      for (let y = 0; y < gameState.curr.shape.length; y++) {
        for (let x = 0; x < gameState.curr.shape[y].length; x++) {
          const ny = gameState.curr.y + y;
          const nx = gameState.curr.x + x;
          if (ny >= 0 && ny < ROWS && nx >= 0 && nx < COLS && gameState.curr.shape[y][x]) {
            boardCopy[ny][nx] = gameState.curr.type;
          }
        }
      }
    }

    for (let y = 0; y < ROWS; y++) {
      text += "|";
      for (let x = 0; x < COLS; x++) {
        const cell = boardCopy[y][x];
        text += cell ? cell + " " : ". ";
      }
      text += "|\n";
    }
    text += "=".repeat(COLS * 2 + 2) + "\n";
    
    if (gameState.next) {
      text += "  Next:\n";
      const nextShape = SHAPES[gameState.next];
      for (let y = 0; y < nextShape.length; y++) {
        let row = "  ";
        for (let x = 0; x < nextShape[y].length; x++) {
          row += nextShape[y][x] ? gameState.next + " " : ". ";
        }
        text += row + "\n";
      }
    }

    if (gameState.paused) text += "\n  --- PAUSED ---\n";
    if (gameState.over) text += "\n  --- GAME OVER ---\n";
    if (gameState.quit) text += "\n  --- QUITTED ---\n";
    if (!gameState.board.length) text += "\n  --- Press 'n' to Start ---\n";
    text += "\n  Keys: <left>/<right> Move, <up> Rotate, <down> Move Down\n";
    text += "  SPC: Hard Drop, n: New Game, p: Pause, q: Quit\n";

    nem.setBufferText(gameState.buffer, text);
  }

  function tick() {
    if (gameState.paused || gameState.over || gameState.quit) return;
    
    if (!collide(gameState.board, gameState.curr, gameState.curr.x, gameState.curr.y + 1)) {
      gameState.curr.y++;
    } else {
      merge(gameState.board, gameState.curr, gameState.curr.x, gameState.curr.y);
      const cleared = clearLines(gameState.board);
      gameState.lines += cleared;
      gameState.score += cleared * 100 * gameState.level;
      gameState.level = Math.floor(gameState.lines / 10) + 1;
      spawn();
    }
    draw();
  }

  function startTimer() {
    if (gameTimer) nem.clearTimeout(gameTimer);
    if (gameState.paused || gameState.over || gameState.quit) return;

    const buffers = nem.call("buffer-list");
    if (!buffers.some(b => b.name === gameState.buffer)) return;

    const speed = Math.max(100, 800 - (gameState.level - 1) * 70);
    gameTimer = nem.setTimeout(() => {
      tick();
      startTimer();
    }, speed);
  }

  function initGame() {
    gameState.board = createBoard();
    gameState.score = 0;
    gameState.lines = 0;
    gameState.level = 1;
    gameState.paused = false;
    gameState.over = false;
    gameState.quit = false;
    gameState.next = null;
    spawn();
    draw();
    startTimer();
  }


  nem.defineMajorMode({
    name: "tetris-mode",
    lighter: "Tetris",
    parent: "special-mode",
    keys: {
      "<left>": "tetris-left",
      "<right>": "tetris-right",
      "<up>": "tetris-rotate",
      "<down>": "tetris-down",
      "SPC": "tetris-hard-drop",
      "n": "tetris-new",
      "p": "tetris-pause",
      "q": "tetris-quit"
    },
    syntax: {
      numbers: false,
      patterns: TYPES.map(type => ({
        match: "(?<=[| ])" + type + "(?=[\\s|])", 
        face: "tetris-" + type
      }))
    }
  });

  nem.defineCommand("tetris-left", function () {
    if (!gameState.curr || gameState.paused || gameState.over || gameState.quit) return;
    if (!collide(gameState.board, gameState.curr, gameState.curr.x - 1, gameState.curr.y)) {
      gameState.curr.x--;
      draw();
    }
  });

  nem.defineCommand("tetris-right", function () {
    if (!gameState.curr || gameState.paused || gameState.over || gameState.quit) return;
    if (!collide(gameState.board, gameState.curr, gameState.curr.x + 1, gameState.curr.y)) {
      gameState.curr.x++;
      draw();
    }
  });

  nem.defineCommand("tetris-rotate", function () {
    if (!gameState.curr || gameState.paused || gameState.over || gameState.quit) return;
    const rotated = rotate(gameState.curr.shape);
    if (!collide(gameState.board, {shape: rotated}, gameState.curr.x, gameState.curr.y)) {
      gameState.curr.shape = rotated;
      draw();
    }
  });

  nem.defineCommand("tetris-down", function () {
    if (!gameState.curr || gameState.paused || gameState.over || gameState.quit) return;
    if (!collide(gameState.board, gameState.curr, gameState.curr.x, gameState.curr.y + 1)) {
      gameState.curr.y++;
      draw();
    }
  });

  nem.defineCommand("tetris-hard-drop", function () {
    if (!gameState.curr || gameState.paused || gameState.over || gameState.quit) return;
    while (!collide(gameState.board, gameState.curr, gameState.curr.x, gameState.curr.y + 1)) {
      gameState.curr.y++;
    }
    merge(gameState.board, gameState.curr, gameState.curr.x, gameState.curr.y);
    const cleared = clearLines(gameState.board);
    gameState.lines += cleared;
    gameState.score += cleared * 100 * gameState.level;
    gameState.level = Math.floor(gameState.lines / 10) + 1;
    spawn();
    draw();
  });

  nem.defineCommand("tetris-new", function () {
    initGame();
  });

  nem.defineCommand("tetris-pause", function () {
    if (!gameState.board.length || gameState.over || gameState.quit) return;
    gameState.paused = !gameState.paused;
    draw();
    if (!gameState.paused) startTimer();
  });



  // 終了時に元のバッファに戻るための変数
  let prevBuffer = null;
  nem.defineCommand("tetris", function () {
    const current = nem.bufferName();
    if (current !== gameState.buffer) {
      prevBuffer = current;
    }
    nem.call("switch-to-buffer", {name: gameState.buffer});
    TYPES.forEach(type => {
      nem.setFace("tetris-" + type, { fg: COLORS[type], bold: true });
    });
    nem.call("tetris-mode");
    initGame();
  }, "Play Tetris");

  // ゲームを終了して元のバッファに戻る
  nem.defineCommand("tetris-quit", function () {
    if (nem.bufferName() !== gameState.buffer) return;
    gameState.quit = true;
    if (gameTimer) nem.clearTimeout(gameTimer);
    gameTimer = null;
    draw();
    if (prevBuffer) {
      const buffers = nem.call("buffer-list");
      if (buffers.some(b => b.name === prevBuffer)) {
        nem.call("switch-to-buffer", {name: prevBuffer});
      } else {
        nem.call("switch-to-buffer", {name: "*scratch*"});
      }
    } else {
      nem.call("switch-to-buffer", {name: "*scratch*"});
    }
  });

})();
