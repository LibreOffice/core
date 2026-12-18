/* global require */

var panelShortcuts = require('../../common/panel_shortcuts');

panelShortcuts.describePanelShortcuts('Impress', 'impress/sidebar.odp', ['Control', 'Shift', 'F5'],
	{ slideTabs: true, transitionsDeck: true });
