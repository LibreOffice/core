/* -*- js-indent-level: 8; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
/* global _ app JSDialog */

/*
 * Control.LatestUpdates - the Latest Updates dialog, one step at a time.
 */

declare var JSDialog: any;

namespace cool {
  interface LatestUpdatesStep {
    // The path of a picture, or null for the welcome slideshow.
    image: string | null;
    imageDark?: string;
    title: string;
    subtitle: string;
    subtitleLink: string | null;
    // Text in square brackets is a link, to the address at the same position in links.
    text: string;
    links: string[];
    // The intro document that the step shows as a card, in place of the picture.
    introDoc?: TemplateData;
  }

  export class LatestUpdates {
    private static readonly modalId = 'latest-updates';
    private static readonly backId = 'latest-updates-back';
    private static readonly nextId = 'latest-updates-next';
    private static readonly progressId = 'latest-updates-progress';
    private static readonly communityUrl = 'https://www.collaboraoffice.org/';

    private stepIndex = 0;

    private onClosed: (() => void) | null = null;

    private presentationShown = false;

    private areaObserver: IntersectionObserver | null = null;

    show(onClosed: () => void): void {
      if (this.isOpen()) return;

      this.stepIndex = 0;
      this.onClosed = onClosed;

      const uiManager = app.map.uiManager;
      const json = uiManager._modalDialogJSON(
        LatestUpdates.modalId,
        _('Latest Updates'),
        true,
        this.buildWidgets(),
        LatestUpdates.nextId + '-button',
      );
      uiManager.showModal(json, [
        {
          id: LatestUpdates.backId,
          type: 'click',
          func: () => this.back(),
        },
        {
          id: LatestUpdates.nextId,
          type: 'click',
          func: () => this.next(),
        },
        {
          id: LatestUpdates.progressId,
          type: 'select',
          func: (
            _objectType: string,
            _eventType: string,
            _object: any,
            step: number,
          ) => this.selectStep(step),
        },
        // Escape and the close button of the title bar.
        { id: '__POPOVER__', type: 'close', func: () => this.close() },
      ]);

      if (window.ThisIsTheQtApp) {
        window.addEventListener('resize', this.syncPresentation);
        app.layoutingService.onDrain(this.preloadViews);
      }
    }

    // The place of the welcome slideshow on its step, as left, top, width and height. The
    // picture area is at the same place on every step.
    private static slideshowPlace(): number[] | null {
      const media = document.querySelector<HTMLElement>(
        '#' +
          LatestUpdates.dialogId() +
          ' .latest-updates-step > .latest-updates-media',
      );
      if (!media || media.clientHeight < 1) return null;

      const rect = media.getBoundingClientRect();
      const width = Math.min(rect.width, (rect.height * 16) / 9);
      const height = (width * 9) / 16;
      return [
        rect.left + (rect.width - width) / 2,
        rect.top + (rect.height - height) / 2,
        width,
        height,
      ];
    }

    private static sendView(action: string, place: number[]): void {
      window.postMobileMessage(
        'WELCOMEVIEW ' +
          action +
          ' ' +
          place.map((value) => value.toFixed(2)).join(' '),
      );
    }

    // CODA-Q loads the welcome slideshow when the dialog opens, at the size that its step
    // gives it, so it is there when its step shows.
    private preloadViews = (): void => {
      const place = LatestUpdates.slideshowPlace();
      if (place) LatestUpdates.sendView('preload', place.slice(2));
    };

    // Shows the slideshow at the moment its step is selected, at the place worked out for it.
    // The place is sent again when the step is laid out.
    private showViewEarly(index: number): void {
      if (!window.ThisIsTheQtApp) return;
      const step = LatestUpdates.steps()[index];
      const place = LatestUpdates.slideshowPlace();
      if (!step || !place || step.image || step.introDoc) return;
      this.presentationShown = true;
      LatestUpdates.sendView('show', place);
    }

    isOpen(): boolean {
      const jsdialog = app.map.jsdialog;
      return !!jsdialog && !!jsdialog.dialogs[LatestUpdates.dialogId()];
    }

    private static dialogId(): string {
      return JSDialog.generateModalId(LatestUpdates.modalId);
    }

    private static button(widgetId: string): HTMLElement | null {
      return document.getElementById(widgetId + '-button');
    }

    private next(): void {
      if (this.stepIndex + 1 < LatestUpdates.steps().length) {
        this.showStep(this.stepIndex + 1);
        return;
      }

      this.close();
    }

    private back(): void {
      if (this.stepIndex > 0) this.showStep(this.stepIndex - 1);
    }

    private selectStep(step: number): void {
      if (
        step >= 0 &&
        step < LatestUpdates.steps().length &&
        step !== this.stepIndex
      )
        this.showStep(step);
    }

    close(): void {
      const onClosed = this.onClosed;
      this.onClosed = null;
      if (this.isOpen()) app.map.uiManager.closeModal(LatestUpdates.dialogId());
      this.closePresentation();
      if (onClosed) onClosed();
    }

    // CODA-Q plays the welcome slideshow in a view of its own, over the dialog. This tells it
    // where the place of the slideshow is, or that it is gone.
    private syncPresentation = (): void => {
      if (!window.ThisIsTheQtApp) return;

      const area = document.querySelector(
        '#' +
          LatestUpdates.dialogId() +
          ' .latest-updates-current .latest-updates-presentation',
      );
      // The dialog can go away with no close of its own, and then the slideshow ends too.
      if (!area && !this.isOpen()) {
        this.closePresentation();
        return;
      }

      // Another step has no place for the slideshow, and a low window gives it no height.
      const rect = area?.getBoundingClientRect();
      if (!area || !rect || rect.width < 1 || rect.height < 1) {
        if (!area) this.areaObserver?.disconnect();
        if (this.presentationShown) {
          this.presentationShown = false;
          window.postMobileMessage('WELCOMEVIEW hide');
        }
        return;
      }
      this.presentationShown = true;
      LatestUpdates.sendView('show', [
        rect.left,
        rect.top,
        rect.width,
        rect.height,
      ]);

      // Runs again when the place of the slideshow leaves the page.
      this.areaObserver?.disconnect();
      this.areaObserver = new IntersectionObserver(() => {
        if (!area.isConnected) this.syncPresentation();
      });
      this.areaObserver.observe(area);
    };

    private closePresentation(): void {
      if (!window.ThisIsTheQtApp) return;
      window.removeEventListener('resize', this.syncPresentation);
      this.areaObserver?.disconnect();
      this.areaObserver = null;
      this.presentationShown = false;
      window.postMobileMessage('WELCOMEVIEW close');
    }

    private showStep(index: number): void {
      const backHadFocus =
        document.activeElement === LatestUpdates.button(LatestUpdates.backId);
      const progress = document.getElementById(LatestUpdates.progressId);
      const progressHadFocus =
        !!progress && progress.contains(document.activeElement);

      this.showViewEarly(index);
      this.stepIndex = index;
      const dialogId = LatestUpdates.dialogId();
      const callback = (
        _objectType: string,
        eventType: string,
        object: any,
        data: any,
      ) => {
        if (object.id === LatestUpdates.nextId && eventType === 'click')
          this.next();
        else if (
          object.id === LatestUpdates.progressId &&
          eventType === 'select'
        )
          this.selectStep(data);
      };

      [this.buildPage(), this.buildProgress(), this.buildNext()].forEach(
        (control) => {
          app.map.fire('jsdialogupdate', {
            data: {
              jsontype: 'dialog',
              action: 'update',
              id: dialogId,
              control: control,
            },
            callback: callback,
          });
        },
      );

      app.map.fire('jsdialogaction', {
        data: {
          jsontype: 'dialog',
          id: dialogId,
          data: {
            action_type: index > 0 ? 'show' : 'hide',
            control_id: LatestUpdates.backId,
          },
        },
      });

      // The new step is on the page once the layout tasks have run.
      app.layoutingService.onDrain(this.syncPresentation);

      // The Next button and the bars are built again in a layout task, and lose the focus
      // there. A bar that had it passes it to the bar of the new step.
      app.layoutingService.onDrain(() => {
        if (this.stepIndex !== index || !this.isOpen()) return;
        const bars = document
          .getElementById(LatestUpdates.progressId)
          ?.querySelectorAll('button');
        if (progressHadFocus && bars && bars[index]) {
          bars[index].focus();
          return;
        }
        const focusId =
          backHadFocus && index > 0 ?
            LatestUpdates.backId
          : LatestUpdates.nextId;
        LatestUpdates.button(focusId)?.focus();
      });
    }

    private buildWidgets(): WidgetJSON[] {
      const back: PushButtonWidget = {
        id: LatestUpdates.backId,
        type: 'pushbutton',
        text: _('Back'),
        visible: false,
      };

      const buttons: ButtonBoxWidget = {
        id: 'latest-updates-buttons',
        type: 'buttonbox',
        layoutstyle: 'end',
        children: [back, this.buildNext()],
      };

      const footer: ContainerWidgetJSON = {
        id: 'latest-updates-footer',
        type: 'container',
        vertical: false,
        children: [this.buildProgress(), buttons],
      };

      return [this.buildPage(), footer];
    }

    private buildPage(): WidgetJSON {
      return {
        id: 'latest-updates-page',
        type: 'customwidget',
        customType: 'latestupdatespage',
        data: { step: this.stepIndex },
      } as CustomWidgetJSON;
    }

    private buildProgress(): ProgressDotsWidgetJSON {
      return {
        id: LatestUpdates.progressId,
        type: 'progressdots',
        count: LatestUpdates.steps().length,
        current: this.stepIndex,
        bars: true,
        selectable: true,
      };
    }

    private buildNext(): PushButtonWidget {
      const isLast = this.stepIndex + 1 === LatestUpdates.steps().length;
      return {
        id: LatestUpdates.nextId,
        type: 'pushbutton',
        text: isLast ? _('Done') : _('Next'),
        has_default: true,
      };
    }

    // The intro document for the type of the open document, in the desktop apps.
    private static introDoc(): TemplateData | null {
      const backstage = app.map.backstageView;
      return backstage ? backstage.getIntroDoc() : null;
    }

    private static isApp(): boolean {
      return window.detect(window.features.welcomeSlideshow);
    }

    // For example collabora-office-26-04-release-notes for 26.04.7.0.
    private static releaseNotesUrl(product: string): string {
      const version = (app.socket.WSDServer.Version || '').split('.');
      const release =
        version.length >= 2 ? version[0] + '-' + version[1] + '-' : '';
      return (
        'https://www.collaboraonline.com/' +
        product +
        '-' +
        release +
        'release-notes/'
      );
    }

    private static steps(): LatestUpdatesStep[] {
      return LatestUpdates.isApp() ?
          LatestUpdates.appSteps()
        : LatestUpdates.browserSteps();
    }

    private static getInvolvedStep(product: string): LatestUpdatesStep {
      const community = LatestUpdates.communityUrl;
      return {
        image: 'welcome/slide3.png',
        title: _('Get Involved'),
        subtitle: 'www.collaboraoffice.org',
        subtitleLink: community,
        text: _(
          // TRANSLATORS: The words in square brackets are links. Keep the brackets around
          // the translated words, in the same order. {0} is the name of the product, such
          // as Collabora Office.
          "Are you interested in contributing but don't know where to start? Head over to the [step-by-step instructions] and build {0}. You can also help out with [translations] or by [filing a bug report].",
        ).replace('{0}', product),
        links: [
          community + 'post/build-code/',
          community + 'post/translate/',
          community + 'post/filebugs/',
        ],
      };
    }

    private static browserSteps(): LatestUpdatesStep[] {
      const product = app.util.getProductName();
      return [
        {
          image: 'welcome/slide1.png',
          imageDark: 'welcome/slide1-dark.png',
          // TRANSLATORS: {0} is the name of the product, such as Collabora Online
          title: _('Explore The New {0}').replace('{0}', product),
          subtitle: product,
          subtitleLink: null,
          text: _(
            // TRANSLATORS: The word in square brackets is a link. Keep the brackets around
            // the translated word.
            'Enjoy the latest developments in online productivity, free for you to use, to explore and to use with others in the browser. Various [apps] are also available for mobile.',
          ),
          links: [
            'https://www.collaboraonline.com/solutions/collabora-office-android-ios/',
          ],
        },
        {
          image: 'welcome/slide2.png',
          title: _('Discover All The Changes'),
          subtitle: product,
          subtitleLink: null,
          text: _(
            // TRANSLATORS: The words in square brackets are a link. Keep the brackets around
            // the translated words. {0} is the name of the product, such as Collabora Online.
            'Check the [release notes] and learn all about the latest {0}, aimed at home users and small teams.',
          ).replace('{0}', product),
          links: [LatestUpdates.releaseNotesUrl('code')],
        },
        LatestUpdates.getInvolvedStep(product),
      ];
    }

    private static appSteps(): LatestUpdatesStep[] {
      const product = app.util.getProductName();
      const community = LatestUpdates.communityUrl;
      return [
        {
          image: 'welcome/slide1.png',
          imageDark: 'welcome/slide1-dark.png',
          // TRANSLATORS: {0} is the name of the product, such as Collabora Office
          title: _('Explore The New {0}').replace('{0}', product),
          subtitle: _('Same look. Same code. Your files, your device.'),
          subtitleLink: null,
          text: _(
            // TRANSLATORS: The words in square brackets are a link. Keep the brackets around
            // the translated words. {0} is the name of the product, such as Collabora Office.
            'The familiar, powerful Collabora Online experience, now running locally on Windows, macOS and Linux. ODF or DOCX, quick edits or deep dives: a clean, beautiful interface that helps you get work done without getting in the way. Check the [release notes] and learn all about the latest {0}.',
          ).replace('{0}', product),
          links: [LatestUpdates.releaseNotesUrl('collabora-office')],
        },
        {
          // CODA-Q plays the welcome slideshow here. The other apps show its picture.
          image: window.ThisIsTheQtApp ? null : 'welcome/welcome.svg',
          title: _('Presentations That Move'),
          subtitle: _('3D transitions and animations'),
          subtitleLink: null,
          text: _(
            'Bring your slides to life with 3D transitions and object animations. Everything renders locally on your graphics card, so it stays smooth even without an internet connection.',
          ),
          links: [],
        },
        {
          image: 'welcome/slide3.png',
          title: _('Open Source And Community'),
          subtitle: _('Your files, your device'),
          subtitleLink: null,
          text: _(
            // TRANSLATORS: The words in square brackets are links. Keep the brackets, in the
            // same order. {0} is the name of the product, such as Collabora Office.
            '{0} is fully open source: no hidden executables, no spyware. Your documents never leave your device, unless you say so. Want to get involved? Head over to the [step-by-step instructions], help out with [translations] or [file a bug report].',
          ).replace('{0}', product),
          links: [
            community + 'post/build-code/',
            community + 'post/translate/',
            community + 'post/filebugs/',
          ],
        },
        ...LatestUpdates.introDocStep(),
      ];
    }

    // The step of the intro document, where the type of the open document has one.
    private static introDocStep(): LatestUpdatesStep[] {
      const introDoc = LatestUpdates.introDoc();
      if (!introDoc) return [];
      return [
        {
          image: null,
          title: _('Learn By Doing'),
          subtitle: '',
          subtitleLink: null,
          text: _(
            'A ready-made document walks you through the features step by step. You try them as you go.',
          ),
          links: [],
          introDoc: introDoc,
        },
      ];
    }

    static buildPageWidget(
      parentContainer: Element,
      data: CustomWidgetJSON,
    ): boolean {
      const steps = LatestUpdates.steps();
      const index = Math.min(
        Math.max(Math.floor(data.data && data.data.step) || 0, 0),
        steps.length - 1,
      );
      // Every step is in the page, one over the other, and only the current one shows. The
      // page is then as high as its highest step, in every language.
      parentContainer.appendChild(
        <div id={data.id} class="latest-updates-page">
          {steps.map((step, i) => LatestUpdates.buildStep(step, i === index))}
        </div>,
      );
      return false;
    }

    private static buildStep(step: LatestUpdatesStep, current: boolean) {
      // The pictures are decorative, so their alt text is empty.
      const image =
        (window.prefs.getBoolean('darkTheme') && step.imageDark) || step.image;
      let media: HTMLElement;
      if (step.introDoc) media = LatestUpdates.buildIntroCard(step.introDoc);
      else if (image) media = <img src={app.LOUtil.getURL(image)} alt="" />;
      else media = LatestUpdates.buildPresentation();

      const subtitle =
        step.subtitleLink ?
          LatestUpdates.buildLink(step.subtitle, step.subtitleLink)
        : step.subtitle;

      const content: HTMLElement = (
        <div
          class={
            'latest-updates-step' + (current ? ' latest-updates-current' : '')
          }
        >
          {step.introDoc ?
            media
          : <div class="latest-updates-media">{media}</div>}
          <div class="latest-updates-title">{step.title}</div>
          {subtitle ?
            <div class="latest-updates-subtitle">{subtitle}</div>
          : null}
          <p class="latest-updates-text">
            {LatestUpdates.buildText(step.text, step.links)}
          </p>
        </div>
      );
      // A step that only gives its height takes no focus and is not read out.
      if (!current) content.inert = true;
      return content;
    }

    private static buildText(text: string, links: string[]): JSXChild[] {
      // Splitting on a capture group gives text, link text, text, link text, ...
      return text.split(/\[([^\]]*)\]/).map((part, i) => {
        const url = i % 2 === 1 ? links[(i - 1) / 2] : undefined;
        return url ? LatestUpdates.buildLink(part, url) : part;
      });
    }

    // The desktop apps open a link of window.open in the system browser.
    private static buildLink(text: string, url: string): HTMLElement {
      return (
        <a
          href={url}
          target="_blank"
          rel="noopener"
          onClick={(event: MouseEvent) => {
            event.preventDefault();
            window.open(url, '_blank', 'noopener');
          }}
        >
          {text}
          <span class="visuallyhidden">{' ' + _('(opens in new tab)')}</span>
        </a>
      );
    }

    // A card with a picture of the intro document. Selecting it opens the document, and the
    // dialog stays open.
    private static buildIntroCard(introDoc: TemplateData): HTMLElement {
      const icons: Record<TemplateType, string> = {
        writer: 'images/x-office-document.svg',
        calc: 'images/x-office-spreadsheet.svg',
        impress: 'images/x-office-presentation.svg',
        draw: 'images/x-office-drawing.svg',
      };
      // Each type of document has a picture of the size of the card, light and dark.
      const picture =
        'welcome/intro-' +
        introDoc.type +
        (window.prefs.getBoolean('darkTheme') ? '-dark' : '') +
        '.png';
      const open = () => app.map.backstageView.triggerNewDocument(introDoc);
      // Enter and Space select the card, as they select a button.
      const onKeyDown = (event: KeyboardEvent) => {
        if (event.key !== 'Enter' && event.key !== ' ') return;
        event.preventDefault();
        if (!event.repeat) open();
      };

      return (
        <div
          class="latest-updates-intro-card"
          role="button"
          tabindex="0"
          onClick={open}
          onKeyDown={onKeyDown}
        >
          <span class="latest-updates-intro-preview">
            <img src={app.LOUtil.getURL(picture)} alt="" />
          </span>
          <span class="latest-updates-intro-row">
            <img src={icons[introDoc.type]} alt="" />
            <span class="latest-updates-intro-texts">
              <span class="latest-updates-intro-title">
                {_('Explore Introduction Template')}
              </span>
              <span class="latest-updates-intro-subtitle">
                {_('A detailed walkthrough of what you can do')}
              </span>
            </span>
            <span class="latest-updates-intro-chevron"></span>
          </span>
        </div>
      );
    }

    // The place of the welcome slideshow, which the app plays in a view of its own.
    private static buildPresentation(): HTMLElement {
      return <div class="latest-updates-presentation" aria-hidden="true"></div>;
    }
  }
}

JSDialog.LatestUpdates = new cool.LatestUpdates();

if (JSDialog.registerCustomWidgetHandler) {
  JSDialog.registerCustomWidgetHandler(
    'latestupdatespage',
    cool.LatestUpdates.buildPageWidget,
  );
}
