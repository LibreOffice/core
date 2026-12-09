window.onload = onLoaded;

var slideCount = 3;
var currentSlide = 1;

function onLoaded() {
	window.addEventListener('message', onMessage, false);

	document.getElementById('welcome-close').onclick = function () {
		onClose();
	}

	document.getElementById('welcome-back').onclick = function () {
		showSlide(currentSlide - 1);
	};

	document.getElementById('welcome-next').onclick = function () {
		showSlide(currentSlide + 1);
	};

	document.getElementById('welcome-done').onclick = function () {
		onClose();
	};

	for (var i = 1; i <= slideCount; i++)
		document.getElementById('slide-' + i + '-indicator').onclick = onStepClick;

	showSlide(1);

	if (window.parent !== window.self) {
		var message = {
			MessageId: 'welcome-translate',
			strings: {}
		};
		getTranslatable(document.body, message.strings);
		window.parent.postMessage(JSON.stringify(message), window.origin);
	}
}

function onClose() {
	if (window.parent !== window.self) {
		window.parent.postMessage('{"MessageId":"welcome-close"}', window.origin);
	}
}

function onStepClick(e) {
	e.preventDefault();
	showSlide(Number(this.id.split('-')[1]));
}

// Shows one slide, fills the step bars up to it, and shows the buttons that fit it.
function showSlide(slide) {
	currentSlide = Math.min(Math.max(slide, 1), slideCount);
	for (var i = 1; i <= slideCount; i++) {
		document.getElementById('slide-' + i).classList.toggle('active', i === currentSlide);
		document.getElementById('slide-' + i + '-indicator').classList.toggle('active', i <= currentSlide);
	}

	var isLast = currentSlide === slideCount;
	document.getElementById('welcome-back').hidden = currentSlide === 1;
	document.getElementById('welcome-next').hidden = isLast;
	document.getElementById('welcome-done').hidden = !isLast;
	document.getElementById(isLast ? 'welcome-done' : 'welcome-next').focus();
}

function onMessage(e) {
	try {
		var msg = JSON.parse(e.data);
		if (e.origin === window.origin && window.parent !== window.self
			&& msg.MessageId === 'welcome-translate') {
			setTranslatable(document.body, msg.strings);
			window.parent.postMessage('{"MessageId":"welcome-show"}', window.origin);
		}
	} catch (err) {
		return;
	}
}

function getTranslatable(root, strings) {
	var children = root.children;
	for (var i = 0; i < children.length; ++i) {
		if (children[i].dataset.translate === 'true') {
			strings[children[i].innerHTML.trim().replace('\n', '')] = '';
		}
		getTranslatable(children[i], strings);
	}
}

function setTranslatable(root, strings) {
	var children = root.children;
	for (var i = 0; i < children.length; ++i) {
		if (children[i].dataset.translate === 'true') {
			children[i].innerHTML = strings[children[i].innerHTML.trim().replace('\n', '')];
		}
		setTranslatable(children[i], strings);
	}
}
