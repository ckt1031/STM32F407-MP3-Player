const form = document.querySelector('#upload-form');
const files = document.querySelector('#files');
const uploadButton = document.querySelector('#upload-button');
const uploadStatus = document.querySelector('#upload-status');
const libraryStatus = document.querySelector('#library-status');
const songsList = document.querySelector('#songs');
const refresh = document.querySelector('#refresh');
const deleteStatus = document.querySelector('#delete-status');
const deleteDialog = document.querySelector('#delete-dialog');

function confirmDelete(name) {
  document.querySelector('#delete-name').textContent = name;
  deleteDialog.returnValue = 'cancel';
  return new Promise((resolve) => {
    deleteDialog.addEventListener('close', () => {
      resolve(deleteDialog.returnValue === 'delete');
    }, { once: true });
    deleteDialog.showModal();
  });
}

function durationLabel(seconds) {
  if (seconds === null) return 'Duration unavailable';
  const total = Math.floor(seconds);
  return `${Math.floor(total / 60)}:${String(total % 60).padStart(2, '0')}`;
}

async function loadSongs() {
  refresh.disabled = true;
  libraryStatus.hidden = false;
  libraryStatus.textContent = 'Loading songs…';
  try {
    const response = await fetch('/v1/api/songs');
    if (!response.ok) throw new Error('Could not load songs. Try refreshing.');
    const songs = await response.json();
    songsList.replaceChildren();
    document.querySelector('#song-count').textContent = songs.length;
    libraryStatus.textContent = 'Your library is empty. Upload an MP3 to get started.';
    libraryStatus.hidden = songs.length > 0;
    for (const song of songs) {
      const row = document.createElement('li');
      row.className = 'list-group-item px-0 py-3 d-flex flex-column flex-sm-row gap-3 justify-content-between';
      const info = document.createElement('div');
      const name = document.createElement('div');
      name.className = 'fw-semibold song-name';
      name.textContent = song.name;
      const duration = document.createElement('small');
      duration.className = 'text-secondary';
      duration.textContent = durationLabel(song.duration);
      info.append(name, duration);
      const download = document.createElement('a');
      download.className = 'align-self-center';
      download.href = song.url;
      download.download = song.name;
      download.textContent = 'Download';
      download.setAttribute('aria-label', `Download ${song.name}`);
      const remove = document.createElement('button');
      remove.type = 'button';
      remove.className = 'btn btn-sm btn-outline-danger';
      remove.textContent = 'Delete';
      remove.setAttribute('aria-label', `Delete ${song.name}`);
      remove.addEventListener('click', async () => {
        if (!await confirmDelete(song.name)) return;
        remove.disabled = true;
        deleteStatus.hidden = true;
        try {
          const response = await fetch(`/v1/api/songs/${encodeURIComponent(song.name)}`, {
            method: 'DELETE',
          });
          if (!response.ok) {
            const body = await response.json();
            throw new Error(typeof body.detail === 'string' ? body.detail : 'Could not delete song.');
          }
          await loadSongs();
        } catch (error) {
          deleteStatus.textContent = error.message;
          deleteStatus.hidden = false;
        } finally {
          remove.disabled = false;
        }
      });
      const actions = document.createElement('div');
      actions.className = 'd-flex gap-3 align-items-center flex-shrink-0';
      actions.append(download, remove);
      row.append(info, actions);
      songsList.append(row);
    }
  } catch (error) {
    libraryStatus.textContent = error.message;
    libraryStatus.hidden = false;
  } finally {
    refresh.disabled = false;
  }
}

form.addEventListener('submit', async (event) => {
  event.preventDefault();
  const selected = Array.from(files.files);
  if (!selected.length) return;
  uploadButton.disabled = true;
  files.disabled = true;
  uploadStatus.hidden = false;
  uploadStatus.className = 'text-secondary mt-2';
  let uploaded = 0;
  const errors = [];
  try {
    for (const [index, file] of selected.entries()) {
      uploadStatus.textContent = `Uploading ${index + 1} of ${selected.length}: ${file.name}`;
      const data = new FormData();
      data.append('file', file);
      try {
        const response = await fetch('/v1/api/songs', { method: 'POST', body: data });
        if (!response.ok) {
          const body = await response.json();
          throw new Error(typeof body.detail === 'string' ? body.detail : 'Upload failed.');
        }
        uploaded += 1;
      } catch (error) {
        errors.push(`${file.name}: ${error.message}`);
      }
    }
    uploadStatus.className = `text-${errors.length ? 'danger' : 'success'} mt-2`;
    uploadStatus.textContent = `Uploaded ${uploaded} of ${selected.length} songs. ${errors.join(' ')}`;
    if (!errors.length) form.reset();
    await loadSongs();
  } finally {
    uploadButton.disabled = false;
    files.disabled = false;
  }
});

refresh.addEventListener('click', loadSongs);
loadSongs();
