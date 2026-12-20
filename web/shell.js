/* Fortbrew web shell: input, audio, canvas blit and room-code helper. */
(function () {
  "use strict";

  var FB_WIDTH = 800;
  var FB_HEIGHT = 450;
  var FB_BTN = {
    FIRE: 1 << 0, BUILD: 1 << 1, INTERACT: 1 << 2, RELOAD: 1 << 3,
    JUMP: 1 << 4, PAUSE: 1 << 5, CONFIRM: 1 << 6, BACK: 1 << 7,
    UP: 1 << 8, DOWN: 1 << 9, LEFT: 1 << 10, RIGHT: 1 << 11
  };
  var STATE_NAMES = ["TITLE", "OUTFITS", "HELP", "CONNECTING", "ROOM BROWSER", "LOBBY", "MATCH", "RESULT"];

  var KEY_BITS = {
    ArrowUp: FB_BTN.UP, KeyW: FB_BTN.UP,
    ArrowDown: FB_BTN.DOWN, KeyS: FB_BTN.DOWN,
    ArrowLeft: FB_BTN.LEFT, KeyA: FB_BTN.LEFT,
    ArrowRight: FB_BTN.RIGHT, KeyD: FB_BTN.RIGHT,
    Enter: FB_BTN.CONFIRM, NumpadEnter: FB_BTN.CONFIRM,
    Escape: FB_BTN.BACK, Backspace: FB_BTN.BACK,
    KeyQ: FB_BTN.BUILD, KeyE: FB_BTN.INTERACT, KeyR: FB_BTN.RELOAD,
    Space: FB_BTN.JUMP, KeyP: FB_BTN.PAUSE
  };
  var PREVENT_KEYS = {
    ArrowUp: 1, ArrowDown: 1, ArrowLeft: 1, ArrowRight: 1, Space: 1, Backspace: 1, Tab: 1
  };

  var canvas = document.getElementById("screen");
  var ctx = canvas.getContext("2d", { alpha: false });
  var loadingEl = document.getElementById("loading");
  var statusEl = document.getElementById("statusText");
  var stateEl = document.getElementById("stateText");
  var soundBtn = document.getElementById("soundBtn");
  var joinForm = document.getElementById("joinForm");
  var joinCode = document.getElementById("joinCode");
  var joinMsg = document.getElementById("joinMsg");

  var Mod = null;
  var rgbaPtr = 0;
  var audioScratchPtr = 0;
  var imageData = null;
  var rgbView = null;
  var running = false;

  var held = Object.create(null);
  var tapBits = 0;
  var fireHeld = false;
  var lookAccumX = 0;
  var lookAccumY = 0;
  var lastTime = 0;
  var lastState = -1;
  var joinPending = false;

  /* ---------------- Audio ---------------- */
  var audioCtx = null;
  var audioNode = null;
  var audioWanted = true;

  function updateSoundButton() {
    if (!audioCtx) { soundBtn.textContent = "SOUND: OFF"; return; }
    soundBtn.textContent = audioWanted ? "SOUND: ON" : "SOUND: OFF";
  }

  function startAudio() {
    if (audioCtx || !Mod) return;
    var AC = window.AudioContext || window.webkitAudioContext;
    if (!AC) { soundBtn.textContent = "SOUND: N/A"; return; }
    try {
      audioCtx = new AC();
      var frames = 2048;
      audioNode = audioCtx.createScriptProcessor(frames, 0, 2);
      audioNode.onaudioprocess = function (ev) {
        var left = ev.outputBuffer.getChannelData(0);
        var right = ev.outputBuffer.getChannelData(1);
        var n = left.length;
        if (n > 2048) n = 2048;
        if (!Mod || !audioWanted) {
          left.fill(0);
          right.fill(0);
          return;
        }
        Mod._fb_web_audio_mix(n);
        var src = new Int16Array(Mod.HEAP16.buffer, audioScratchPtr, n * 2);
        for (var i = 0; i < n; i++) {
          left[i] = src[i * 2] / 32768;
          right[i] = src[i * 2 + 1] / 32768;
        }
      };
      audioNode.connect(audioCtx.destination);
      updateSoundButton();
      resumeAudio();
    } catch (e) {
      soundBtn.textContent = "SOUND: N/A";
    }
  }

  function resumeAudio() {
    if (audioCtx && audioCtx.state === "suspended") {
      audioCtx.resume().catch(function () {});
    }
  }

  soundBtn.addEventListener("click", function () {
    if (!audioCtx) {
      audioWanted = true;
      startAudio();
    } else {
      audioWanted = !audioWanted;
      if (audioWanted) resumeAudio();
      updateSoundButton();
    }
    soundBtn.blur();
  });

  document.addEventListener("pointerdown", function () {
    startAudio();
    resumeAudio();
  }, { passive: true });

  /* ---------------- Input ---------------- */
  function isLocked() {
    return document.pointerLockElement === canvas;
  }

  function clearInput() {
    held = Object.create(null);
    tapBits = 0;
    fireHeld = false;
    lookAccumX = 0;
    lookAccumY = 0;
  }

  function currentButtons() {
    var bits = tapBits | (fireHeld ? FB_BTN.FIRE : 0);
    for (var code in held) {
      if (held[code] && KEY_BITS[code]) bits |= KEY_BITS[code];
    }
    return bits >>> 0;
  }

  window.addEventListener("keydown", function (ev) {
    if (ev.target && (ev.target.tagName === "INPUT" || ev.target.tagName === "TEXTAREA")) return;
    if (PREVENT_KEYS[ev.code]) ev.preventDefault();
    if (ev.ctrlKey || ev.metaKey || ev.altKey) return;
    startAudio();
    resumeAudio();
    var bit = KEY_BITS[ev.code];
    if (!bit) return;
    if (!ev.repeat) {
      tapBits |= bit;
      held[ev.code] = true;
    }
  });

  window.addEventListener("keyup", function (ev) {
    if (held[ev.code]) held[ev.code] = false;
  });

  window.addEventListener("blur", clearInput);

  canvas.addEventListener("contextmenu", function (ev) { ev.preventDefault(); });

  canvas.addEventListener("mousedown", function (ev) {
    if (ev.button !== 0) return;
    ev.preventDefault();
    startAudio();
    resumeAudio();
    fireHeld = true;
    if (!isLocked()) {
      try {
        var p = canvas.requestPointerLock && canvas.requestPointerLock();
        if (p && p.catch) p.catch(function () {});
      } catch (e) {}
    }
  });

  window.addEventListener("mouseup", function (ev) {
    if (ev.button === 0) fireHeld = false;
  });

  window.addEventListener("mousemove", function (ev) {
    if (!Mod) return;
    if (isLocked() || (ev.buttons & 3) !== 0) {
      var sens = isLocked() ? 0.0026 : 0.0030;
      lookAccumX += (ev.movementX || 0) * sens;
      lookAccumY -= (ev.movementY || 0) * sens;
      if (lookAccumX > 0.6) lookAccumX = 0.6;
      if (lookAccumX < -0.6) lookAccumX = -0.6;
      if (lookAccumY > 0.6) lookAccumY = 0.6;
      if (lookAccumY < -0.6) lookAccumY = -0.6;
    }
  });

  document.addEventListener("pointerlockchange", function () {
    if (isLocked()) {
      setStatus("Mouse captured. Press Esc to release it. Enter = confirm, Esc = back.");
    } else {
      fireHeld = false;
      setStatus("Mouse released. Click the game to capture it again.");
    }
  });

  function setStatus(text) {
    statusEl.textContent = text;
  }

  /* ---------------- Join by code ---------------- */
  joinCode.addEventListener("input", function () {
    joinCode.value = joinCode.value.replace(/[^a-zA-Z0-9]/g, "").toUpperCase().slice(0, 4);
  });

  joinForm.addEventListener("submit", function (ev) {
    ev.preventDefault();
    if (!Mod) return;
    var code = joinCode.value.trim().toUpperCase();
    if (code.length !== 4) {
      joinMsg.textContent = "Enter the 4-letter room code shown in the host lobby.";
      return;
    }
    var before = Mod._fb_web_state();
    var rc = Mod.ccall("fb_web_join_code", "number", ["string"], [code]);
    if (rc === 0) {
      joinPending = true;
      joinMsg.textContent = "Joining room " + code + "...";
      joinCode.blur();
    } else if (before === 3 || before === 4 || before === 5 || before === 6) {
      joinMsg.textContent = "You are already in a room screen. Leave it first, then join " + code + ".";
    } else {
      joinMsg.textContent = "Join from the title screen or the room browser.";
    }
  });

  /* ---------------- Main loop ---------------- */
  function frame(now) {
    if (!running) return;
    requestAnimationFrame(frame);
    if (!Mod) return;
    var dt = (now - lastTime) / 1000;
    if (!(dt > 0) || dt > 0.08) dt = 0.016;
    lastTime = now;

    var moveY = ((held.KeyW || held.ArrowUp) ? 1 : 0) - ((held.KeyS || held.ArrowDown) ? 1 : 0);
    var moveX = ((held.KeyD || held.ArrowRight) ? 1 : 0) - ((held.KeyA || held.ArrowLeft) ? 1 : 0);
    Mod._fb_web_set_input(moveX, moveY, lookAccumX, lookAccumY, currentButtons(), 0, 0, 0, 0);
    lookAccumX = 0;
    lookAccumY = 0;
    tapBits = 0;

    Mod._fb_web_tick(dt);
    Mod._fb_web_render_rgba();
    imageData.data.set(rgbView);
    ctx.putImageData(imageData, 0, 0);

    var st = Mod._fb_web_state();
    if (st !== lastState) {
      lastState = st;
      stateEl.textContent = STATE_NAMES[st] || ("STATE " + st);
      if (joinPending) {
        joinPending = false;
        if (st === 3 || st === 5 || st === 6) {
          joinMsg.textContent = "Joining room " + joinCode.value.toUpperCase() + "...";
        } else if (st === 4) {
          joinMsg.textContent = "Room not found or host offline. Pick a live room from the list.";
        }
      }
    }
  }

  function boot() {
    if (typeof FortbrewModule !== "function") {
      loadingEl.textContent = "fortbrew.js failed to load";
      return;
    }
    FortbrewModule().then(function (m) {
      Mod = m;
      Mod._fb_web_init(FB_WIDTH, FB_HEIGHT);
      canvas.width = Mod._fb_web_width();
      canvas.height = Mod._fb_web_height();
      rgbaPtr = Mod._fb_web_rgba_buffer();
      audioScratchPtr = Mod._fb_web_audio_buffer();
      imageData = ctx.createImageData(canvas.width, canvas.height);
      rgbView = new Uint8Array(Mod.HEAPU8.buffer, rgbaPtr, canvas.width * canvas.height * 4);
      ctx.imageSmoothingEnabled = false;
      loadingEl.classList.add("hidden");
      running = true;
      lastTime = performance.now();
      requestAnimationFrame(frame);
      setStatus("Click the game to capture the mouse. Enter = select, Esc = back.");
    }).catch(function (err) {
      loadingEl.textContent = "LOAD ERROR: " + (err && err.message ? err.message : err);
      if (window.console) console.error(err);
    });
  }

  window.addEventListener("load", boot);

  /* Small debug hook for automated checks. */
  window.fortbrew = {
    press: function (code) {
      var bit = KEY_BITS[code];
      if (bit) tapBits |= bit;
    },
    state: function () { return Mod ? Mod._fb_web_state() : -1; },
    roomCode: function () { return Mod ? Mod.UTF8ToString(Mod._fb_web_room_code_str()) : ""; },
    servers: function () {
      if (!Mod) return [];
      var n = Mod._fb_web_server_count();
      var out = [];
      for (var i = 0; i < n; i++) out.push(Mod.UTF8ToString(Mod._fb_web_server_code(i)));
      return out;
    },
    /* [state, online_phase, x, z, hp, alive, remotes, r0.x, r0.z, r0.hp, score, elapsed_ms, storm_r, local_alive, shield, remotes] */
    info: function () {
      if (!Mod) return null;
      var ptr = Mod._fb_web_debug_info();
      var view = new Float32Array(Mod.HEAPU8.buffer, ptr, 16);
      return Array.prototype.slice.call(view);
    }
  };
})();
