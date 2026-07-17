'use strict';

function uploadFile({ endpoint, file, token, onProgress }) {
  return new Promise((resolve, reject) => {
    const request = new XMLHttpRequest();
    request.open('POST', endpoint);
    request.setRequestHeader('Authorization', `Bearer ${token}`);
    request.responseType = 'json';
    request.upload.addEventListener('progress', (event) => {
      if (event.lengthComputable && onProgress) {
        onProgress(Math.round((event.loaded / event.total) * 100));
      }
    });
    request.addEventListener('load', () => {
      const response = request.response || {};
      if (request.status >= 200 && request.status < 300) {
        resolve(response);
      } else {
        reject(new Error(response.error || `Upload failed with HTTP ${request.status}`));
      }
    });
    request.addEventListener('error', () => reject(new Error('Upload network error')));
    request.addEventListener('abort', () => reject(new Error('Upload cancelled')));

    const body = new FormData();
    body.append('file', file, file.name);
    request.send(body);
  });
}

async function requestDownloadUrl({ endpoint, token }) {
  const response = await fetch(endpoint, {
    method: 'POST',
    headers: {
      Authorization: `Bearer ${token}`
    }
  });
  const body = await response.json().catch(() => ({}));
  if (!response.ok) {
    throw new Error(body.error || `File access failed with HTTP ${response.status}`);
  }
  return body;
}

window.ChatUpload = {
  uploadFile,
  requestDownloadUrl
};
