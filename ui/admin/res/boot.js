// Starts the panel. A slow or flaky link (a CDN in front, a bad mobile network) can lose one of the many small files:
// then the page is loaded again by itself a few times, and after that a button is shown instead of an endless spinner.
(function () {
  var KEY = 'mikrobaseBootTries'
  var tries = 0
  try { tries = parseInt(sessionStorage.getItem(KEY) || '0', 10) || 0 } catch (e) {}
  var done = false

  function fail(error) {
    if (done) return
    done = true
    if (window.console) console.error('MikroBase failed to start:', error)
    if (tries < 3) {
      try { sessionStorage.setItem(KEY, String(tries + 1)) } catch (e) {}
      setTimeout(function () { location.reload() }, 1200 + tries * 1500)
      return
    }
    try { sessionStorage.removeItem(KEY) } catch (e) {}
    var box = document.querySelector('#loadingScreen .text-center')
    if (box) {
      box.innerHTML = '<p class="mt-3 text-muted">The page could not be loaded completely. Check the connection and try again.</p>' +
        '<button class="btn btn-warning" id="bootRetry">Try again</button>'
      // (an inline onclick is blocked by the Content-Security-Policy)
      document.getElementById('bootRetry').addEventListener('click', function () { location.reload() })
    }
  }
  window.mikrobaseBootFailed = fail
  window.mikrobaseBootOk = function () {
    done = true
    try { sessionStorage.removeItem(KEY) } catch (e) {}
  }
  // a file that never arrives
  setTimeout(function () { if (!done) fail('timeout') }, 30000)
  import('../vue/main.js').catch(fail)
})()
