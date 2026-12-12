#include "WasmVideoPlayer.h"
#include <iostream>

#ifdef __EMSCRIPTEN__

EM_JS(int, js_CreatePlayer, (), {
  Module.genericVideoPlayers = Module.genericVideoPlayers || {};
  Module.nextVideoId = (Module.nextVideoId || 0) + 1;
  Module.genericVideoPlayers[Module.nextVideoId] = {};
  return Module.nextVideoId;
});

EM_JS(void, js_LoadVideo, (int id, const char *url), {
  var player = Module.genericVideoPlayers[id];
  player.path = UTF8ToString(url);
  // Load runs before the engine switches from menu to cutscene.
  player.replay = Module['_GetJSGameState']() === 1;
});

EM_JS(void, js_PlayVideo, (int id), {
  var player = Module.genericVideoPlayers[id];
  if (player.finish && !player.ended) {
    player.play();
    return;
  }
  player.ended = false;
  var layer = document.createElement('div');
  layer.style.cssText = 'position:absolute;inset:0;z-index:10000;background:black;display:grid;place-items:center;color:white;text-align:center;font:20px sans-serif;cursor:pointer;touch-action:none';
  var video = player.video = document.createElement('video');
  video.playsInline = true;
  video.style.cssText = 'position:absolute;inset:0;width:100%;height:100%;object-fit:contain';
  var message = document.createElement('div');
  message.style.cssText = 'position:relative;padding:1em;white-space:pre-line;line-height:1.6';
  message.textContent = 'Loading movie…  Esc or tap to skip';
  layer.append(video, message);
  (document.getElementById('gameContainer') || document.body).appendChild(layer);

  var music = window.musicGainNode;
  var oldGain = music && music.gain.value;
  if (music) music.gain.value = 0;
  var blocked = false;
  var failed = false;
  var finish = player.finish = function() {
    if (player.ended) return;
    player.ended = true;
    window.removeEventListener('keydown', key, true);
    cancelAnimationFrame(player.poll);
    video.onended = video.onerror = video.onplaying = null;
    video.pause();
    video.removeAttribute('src');
    video.load();
    layer.remove();
    if (music) music.gain.value = oldGain;
    if (Module['canvas']) Module['canvas'].focus();
  };
  function fail() {
    if (player.ended || failed) return;
    failed = true;
    blocked = false;
    video.pause();
    if (!player.replay) {
      finish();
      return;
    }
    message.textContent = 'Cannot play ' + player.path + '\nCheck the filename and browser codec support.\nPress Esc or tap to return.';
  }
  player.play = function() {
    blocked = false;
    video.play().catch(function(error) {
      if (player.ended || failed) return;
      if (error.name === 'NotAllowedError') {
        blocked = true;
        message.textContent = 'Click or press Enter to play. Esc to skip.';
      } else {
        fail();
      }
    });
  };
  function activate() {
    if (blocked) player.play();
    else finish();
  }
  function key(e) {
    if (e.key !== 'Escape' && e.key !== 'Enter') return;
    e.preventDefault();
    e.stopImmediatePropagation();
    if (e.repeat) return;
    if (e.key === 'Escape') finish();
    else activate();
  }
  window.addEventListener('keydown', key, true);
  layer.onclick = activate;
  // A held menu selection must be released before it can skip the movie.
  var held = true;
  function poll() {
    var pressed = Array.from(navigator.getGamepads()).some(function(pad) {
      return pad && [0, 9].some(function(i) {
        return pad.buttons[i] && pad.buttons[i].pressed;
      });
    });
    if (pressed && !held) activate();
    held = pressed;
    if (!player.ended) player.poll = requestAnimationFrame(poll);
  }
  if (navigator.getGamepads) poll();
  video.onended = finish;
  video.onerror = fail;
  video.onplaying = function() { message.textContent = ''; };
  video.src = player.path;
  player.play();
});

EM_JS(void, js_StopVideo, (int id), {
  var player = Module.genericVideoPlayers[id];
  if (player && player.finish) player.finish();
});

EM_JS(void, js_DestroyPlayer, (int id), {
  var player = Module.genericVideoPlayers[id];
  if (player && player.finish) player.finish();
  delete Module.genericVideoPlayers[id];
});

EM_JS(int, js_HasEnded, (int id), {
  var player = Module.genericVideoPlayers[id];
  return !player || player.ended;
});

EM_JS(void, js_PauseVideo, (int id), {
  var player = Module.genericVideoPlayers[id];
  if (player && player.video)
    player.video.pause();
});

WasmVideoPlayer::WasmVideoPlayer()
    : m_isPlaying(false), m_duration(0.0), m_currentTime(0.0), m_width(0),
      m_height(0), m_jsPlayerHandle(0) {
  m_jsPlayerHandle = js_CreatePlayer();
}

WasmVideoPlayer::~WasmVideoPlayer() { js_DestroyPlayer(m_jsPlayerHandle); }

bool WasmVideoPlayer::Load(const std::string &source) {
  m_currentSource = source;
  js_LoadVideo(m_jsPlayerHandle, source.c_str());
  return true;
}

void WasmVideoPlayer::Play() {
  js_PlayVideo(m_jsPlayerHandle);
  m_isPlaying = true;
}

void WasmVideoPlayer::Pause() {
  js_PauseVideo(m_jsPlayerHandle);
  m_isPlaying = false;
}

void WasmVideoPlayer::Stop() {
  js_StopVideo(m_jsPlayerHandle);
  m_isPlaying = false;
  Seek(0.0);
}

void WasmVideoPlayer::Seek(double timeSeconds) {
  // js_SeekVideo(m_jsPlayerHandle, timeSeconds); // TODO
  m_currentTime = timeSeconds;
}

void WasmVideoPlayer::Update(float deltaTime) {
  if (m_isPlaying && js_HasEnded(m_jsPlayerHandle))
    OnVideoEnded();
}

void WasmVideoPlayer::OnVideoEnded() {
  m_isPlaying = false;
}

std::shared_ptr<ITexture> WasmVideoPlayer::GetFrameTexture() {
  // In a real WebCodecs+WebGPU implementation, here we would:
  // 1. Check if we have a decoded VideoFrame in JS.
  // 2. Import it as WGPUExternalTexture.
  // 3. Wrap it in our ITexture interface.

  // Returning dummy for now as the bridge is complex
  return m_currentFrameTexture;
}

void WasmVideoPlayer::OnVideoLoaded(double duration, int width, int height) {
  m_duration = duration;
  m_width = width;
  m_height = height;
}

void WasmVideoPlayer::OnFrameDecoded(int textureId, int width, int height) {
  // Update m_currentFrameTexture with new texture ID from WebGL
}

#endif
