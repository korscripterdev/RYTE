// Runs inside the page. acquireRyteApi() (or acquireVsCodeApi()) talks to extension.js.
const api = acquireRyteApi();
let files = [];
const list = document.getElementById('files');
const filter = document.getElementById('filter');

// State survives reloading the page (setState / getState).
const saved = api.getState();
if (saved) {
	filter.value = saved.filter || '';
}

function render() {
	const text = filter.value.toLowerCase();
	list.innerHTML = '';
	for (const file of files.filter((f) => f.name.toLowerCase().includes(text))) {
		const li = document.createElement('li');
		li.textContent = file.name;
		li.onclick = () => api.postMessage({ type: 'open', path: file.path });
		list.appendChild(li);
	}
	api.setState({ filter: filter.value });
}

// Messages from the extension.
window.addEventListener('message', (event) => {
	if (event.data.type === 'files') {
		files = event.data.files;
		render();
	}
});

filter.addEventListener('input', render);
document.getElementById('hello').onclick = () => api.postMessage({ type: 'hello', text: 'Hi from the webview!' });
document.getElementById('refresh').onclick = () => api.postMessage({ type: 'refresh' });
api.postMessage({ type: 'ready' });
