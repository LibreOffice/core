// @ts-strict-ignore -*- Mode: JavaScript; js-indent-level: 8; fill-column: 100 -*-

/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
/* global _ */

/*
 * Backstage chrome: the top header bar (title + close button) and the
 * left sidebar (back-to-document button + tab list). The view passes in
 * tab configs and click handlers; this file owns only the structure.
 */

namespace BackstageTemplates {
  interface HeaderProps {
    isStarterMode: boolean;
    closeButtonEnabled: boolean;
    onClose: () => void;
  }

  interface SidebarProps {
    isStarterMode: boolean;
    tabs: BackstageTabConfig[];
    onTabClick: (config: BackstageTabConfig) => void;
    onBackClick: () => void;
    saveTabRef: (el: HTMLElement) => void;
  }

  export interface ShellProps {
    isStarterMode: boolean;
    closeButtonEnabled: boolean;
    tabs: BackstageTabConfig[];
    onTabClick: (config: BackstageTabConfig) => void;
    onClose: () => void;
    onBackClick: () => void;
    saveTabRef: (el: HTMLElement) => void;
    contentAreaRef: (el: HTMLElement) => void;
  }

  export function shell(props: ShellProps): HTMLElement {
    const containerClass =
      props.isStarterMode ?
        'backstage-view hidden is-starter-mode'
      : 'backstage-view hidden';

    return (
      <div class={containerClass} id="backstage-view" tabindex="-1">
        {header({
          isStarterMode: props.isStarterMode,
          closeButtonEnabled: props.closeButtonEnabled,
          onClose: props.onClose,
        })}
        <div class="backstage-main-wrapper">
          {sidebar({
            isStarterMode: props.isStarterMode,
            tabs: props.tabs,
            onTabClick: props.onTabClick,
            onBackClick: props.onBackClick,
            saveTabRef: props.saveTabRef,
          })}
          <div class="backstage-content" ref={props.contentAreaRef} />
        </div>
      </div>
    );
  }

  export function header(props: HeaderProps): HTMLElement {
    return (
      <div class="backstage-header">
        <span class="backstage-header-title">Collabora Office</span>
        {props.isStarterMode || !props.closeButtonEnabled ? null : (
          closeButton(props.onClose)
        )}
      </div>
    );
  }

  function closeButton(onClose: () => void): HTMLElement {
    return (
      <div
        class="backstage-header-close"
        role="button"
        tabindex="0"
        aria-label={_('Close backstage')}
        title={_('Close backstage')}
        onClick={onClose}
      >
        <span class="backstage-header-close-icon" aria-hidden="true" />
      </div>
    );
  }

  export function sidebar(props: SidebarProps): HTMLElement {
    return (
      <div class="backstage-sidebar" role="tablist">
        {props.isStarterMode ? null : backButton(props.onBackClick)}
        <div class="backstage-sidebar-tabs">
          {props.tabs
            .filter((c) => c.visible !== false)
            .map((c) => tabElement(c, props))}
        </div>
        {websiteLink()}
      </div>
    );
  }

  function websiteLink(): HTMLElement {
    const url = (window as any).brandWebsiteURL;
    if (!window.mode.isCODesktop() || typeof url !== 'string' || !url)
      return null;
    const host = new URL(url).hostname.replace(/^www\./, '');
    return (
      <a
        class="backstage-sidebar-link"
        href={url}
        target="_blank"
        rel="noopener"
        onClick={(e: MouseEvent) => {
          e.preventDefault();
          window.open(url, '_blank');
        }}
      >
        <span>{host}</span>
        <span class="backstage-sidebar-link-icon" aria-hidden="true" />
        <span class="visuallyhidden">{_('(opens in new tab)')}</span>
      </a>
    );
  }

  function backButton(onClick: () => void): HTMLElement {
    return (
      <div
        class="backstage-sidebar-back"
        role="button"
        tabindex="0"
        aria-label={_('Back to document')}
        title={_('Back to document')}
        onClick={onClick}
      >
        <span class="backstage-sidebar-back-icon" aria-hidden="true" />
      </div>
    );
  }

  function tabElement(
    config: BackstageTabConfig,
    props: SidebarProps,
  ): HTMLElement {
    const isSeparator = config.type === 'separator';
    return (
      <div
        class={`backstage-sidebar-item${isSeparator ? ' separator' : ''}`}
        id={`backstage-${config.id}`}
        role={isSeparator ? 'separator' : 'button'}
        tabindex={isSeparator ? undefined : '0'}
        aria-disabled={config.disabled ? 'true' : undefined}
        title={config.tooltip}
        ref={(el) => {
          if (config.id === 'save') props.saveTabRef(el);
        }}
        onClick={() => !isSeparator && props.onTabClick(config)}
      >
        {config.icon ?
          <span class="backstage-sidebar-icon" aria-hidden="true">
            {BackstageTemplates.inlineIcon(config.icon)}
          </span>
        : null}
        <span>{config.label}</span>
      </div>
    );
  }
}
