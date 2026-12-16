import UIKit

/// Swamp background: deep water gradient with a scale pattern, drawn once and
/// cached by UIKit. No images, no assets, nothing to ship wrong.
final class SwampBackground: UIView {

    override init(frame: CGRect) {
        super.init(frame: frame)
        isOpaque = true
        backgroundColor = Palette.deep
    }

    required init?(coder: NSCoder) { fatalError("unused") }

    override func draw(_ rect: CGRect) {
        guard let ctx = UIGraphicsGetCurrentContext() else { return }

        let colors = [Palette.deep.cgColor, Palette.swamp.cgColor] as CFArray
        if let gradient = CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(),
                                     colors: colors, locations: [0, 1]) {
            ctx.drawLinearGradient(gradient,
                                   start: CGPoint(x: 0, y: 0),
                                   end: CGPoint(x: 0, y: bounds.height),
                                   options: [])
        }

        // scales: overlapping arcs, 28pt pitch
        ctx.setStrokeColor(Palette.scale.cgColor)
        ctx.setLineWidth(1)
        let pitch: CGFloat = 28
        var row = 0
        var y: CGFloat = -pitch
        while y < bounds.height + pitch {
            var x: CGFloat = (row % 2 == 0) ? -pitch : -pitch / 2
            while x < bounds.width + pitch {
                let arc = UIBezierPath(arcCenter: CGPoint(x: x, y: y),
                                       radius: pitch * 0.62,
                                       startAngle: .pi * 0.15,
                                       endAngle: .pi * 0.85,
                                       clockwise: true)
                ctx.addPath(arc.cgPath)
                x += pitch
            }
            row += 1
            y += pitch * 0.62
        }
        ctx.strokePath()
    }
}

enum Palette {
    static let deep = UIColor(red: 0.03, green: 0.07, blue: 0.05, alpha: 1)
    static let swamp = UIColor(red: 0.07, green: 0.16, blue: 0.11, alpha: 1)
    static let scale = UIColor(red: 0.13, green: 0.35, blue: 0.22, alpha: 0.35)
    static let moss = UIColor(red: 0.31, green: 0.75, blue: 0.48, alpha: 1)
    static let tooth = UIColor(red: 0.91, green: 0.95, blue: 0.87, alpha: 1)
    static let mud = UIColor(red: 0.55, green: 0.62, blue: 0.55, alpha: 1)
    static let jaw = UIColor(red: 0.85, green: 0.35, blue: 0.25, alpha: 1)
}

final class ViewController: UIViewController {

    private let statusLabel = UILabel()
    private let statusDetail = UILabel()
    private let logView = UITextView()
    private let jawButton = UIButton(type: .system)
    private let restoreButton = UIButton(type: .system)
    private let optionsCard = UIView()
    private let pmNames = ["cydia", "sileo", "zebra"]
    private var pmButtons: [UIButton] = []
    private let pwField = UITextField()
    private let tweaksButton = UIButton(type: .system)
    private let safeButton = UIButton(type: .system)

    private let monitor = UILabel()
    private var device = DeviceInfo.current
    private var busy = false

    override func viewDidLoad() {
        super.viewDidLoad()

        view.addSubview(SwampBackground(frame: view.bounds))
        view.subviews.first?.autoresizingMask = [.flexibleWidth, .flexibleHeight]

        buildHeader()
        buildStatus()
        buildOptions()
        buildButtons()
        buildLog()

        GTRLogger.shared.log("gat0r / swamp opened")
        refresh()
    }

    override func viewWillAppear(_ animated: Bool) {
        super.viewWillAppear(animated)
        device = DeviceInfo.current
        refresh()
    }

    // MARK: - construction

    private func buildHeader() {
        let gator = UILabel()
        gator.text = "🐊"
        gator.font = .systemFont(ofSize: 44)
        gator.translatesAutoresizingMaskIntoConstraints = false

        let wordmark = UILabel()
        wordmark.text = "GAT0R"
        wordmark.font = UIFont(name: "HelveticaNeue-Thin", size: 46)
            ?? .systemFont(ofSize: 46, weight: .thin)
        wordmark.textColor = Palette.tooth
        wordmark.translatesAutoresizingMaskIntoConstraints = false

        let tag = UILabel()
        tag.text = "swamp-grade iOS 11 jailbreak  ·  11.0 – 11.4.1"
        tag.font = .systemFont(ofSize: 12, weight: .medium)
        tag.textColor = Palette.mud
        tag.translatesAutoresizingMaskIntoConstraints = false

        view.addSubview(gator)
        view.addSubview(wordmark)
        view.addSubview(tag)

        NSLayoutConstraint.activate([
            gator.leadingAnchor.constraint(equalTo: view.safeAreaLayoutGuide.leadingAnchor, constant: 20),
            gator.topAnchor.constraint(equalTo: view.safeAreaLayoutGuide.topAnchor, constant: 12),
            wordmark.leadingAnchor.constraint(equalTo: gator.trailingAnchor, constant: 10),
            wordmark.centerYAnchor.constraint(equalTo: gator.centerYAnchor),
            tag.leadingAnchor.constraint(equalTo: gator.leadingAnchor),
            tag.topAnchor.constraint(equalTo: gator.bottomAnchor, constant: 2)
        ])
    }

    private func buildStatus() {
        let card = UIView()
        card.backgroundColor = Palette.swamp
        card.layer.cornerRadius = 18
        card.layer.borderWidth = 1
        card.layer.borderColor = Palette.scale.cgColor
        card.translatesAutoresizingMaskIntoConstraints = false

        statusLabel.font = UIFont(name: "HelveticaNeue-Bold", size: 22)
            ?? .systemFont(ofSize: 22, weight: .bold)
        statusLabel.textColor = Palette.tooth
        statusLabel.translatesAutoresizingMaskIntoConstraints = false

        statusDetail.font = .systemFont(ofSize: 12)
        statusDetail.textColor = Palette.mud
        statusDetail.numberOfLines = 0
        statusDetail.translatesAutoresizingMaskIntoConstraints = false

        card.addSubview(statusLabel)
        card.addSubview(statusDetail)
        view.addSubview(card)

        NSLayoutConstraint.activate([
            card.topAnchor.constraint(equalTo: view.safeAreaLayoutGuide.topAnchor, constant: 92),
            card.leadingAnchor.constraint(equalTo: view.leadingAnchor, constant: 16),
            card.trailingAnchor.constraint(equalTo: view.trailingAnchor, constant: -16),

            statusLabel.topAnchor.constraint(equalTo: card.topAnchor, constant: 16),
            statusLabel.leadingAnchor.constraint(equalTo: card.leadingAnchor, constant: 16),

            statusDetail.topAnchor.constraint(equalTo: statusLabel.bottomAnchor, constant: 6),
            statusDetail.leadingAnchor.constraint(equalTo: card.leadingAnchor, constant: 16),
            statusDetail.trailingAnchor.constraint(equalTo: card.trailingAnchor, constant: -16),
            statusDetail.bottomAnchor.constraint(equalTo: card.bottomAnchor, constant: -16)
        ])
    }

    private func style(_ b: UIButton, fill: UIColor, text: UIColor, border: UIColor) {
        b.backgroundColor = fill
        b.setTitleColor(text, for: .normal)
        b.titleLabel?.font = UIFont(name: "HelveticaNeue-Bold", size: 16)
            ?? .systemFont(ofSize: 16, weight: .bold)
        b.layer.cornerRadius = 14
        b.layer.borderWidth = 1
        b.layer.borderColor = border.cgColor
        b.translatesAutoresizingMaskIntoConstraints = false
    }

    private func buildButtons() {
        style(jawButton, fill: Palette.moss, text: Palette.deep, border: Palette.moss)
        jawButton.setTitle("INITIATE JAWBITE", for: .normal)
        jawButton.addTarget(self, action: #selector(bite), for: .touchUpInside)

        style(restoreButton, fill: .clear, text: Palette.jaw, border: Palette.jaw)
        restoreButton.setTitle("RESTORE ROOTFS", for: .normal)
        restoreButton.addTarget(self, action: #selector(restore), for: .touchUpInside)

        let diag = UIButton(type: .system)
        style(diag, fill: .clear, text: Palette.mud, border: Palette.scale)
        diag.setTitle("DIAGNOSTICS", for: .normal)
        diag.addTarget(self, action: #selector(openDiagnostics), for: .touchUpInside)

        let row = UIStackView(arrangedSubviews: [jawButton, restoreButton])
        row.axis = .horizontal
        row.spacing = 10
        row.distribution = .fillEqually

        let stack = UIStackView(arrangedSubviews: [row, diag])
        stack.axis = .vertical
        stack.spacing = 10
        stack.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(stack)

        NSLayoutConstraint.activate([
            stack.leadingAnchor.constraint(equalTo: view.leadingAnchor, constant: 16),
            stack.trailingAnchor.constraint(equalTo: view.trailingAnchor, constant: -16),
            stack.topAnchor.constraint(equalTo: optionsCard.bottomAnchor, constant: 14),
            jawButton.heightAnchor.constraint(equalToConstant: 52),
            diag.heightAnchor.constraint(equalToConstant: 40)
        ])
    }

    private func buildLog() {
        logView.backgroundColor = UIColor(red: 0.02, green: 0.05, blue: 0.03, alpha: 0.9)
        logView.textColor = Palette.moss
        logView.font = UIFont(name: "Menlo-Regular", size: 11) ?? .systemFont(ofSize: 11)
        logView.layer.cornerRadius = 14
        logView.layer.borderWidth = 1
        logView.layer.borderColor = Palette.scale.cgColor
        logView.textContainerInset = UIEdgeInsets(top: 10, left: 10, bottom: 10, right: 10)
        logView.isEditable = false
        logView.translatesAutoresizingMaskIntoConstraints = false
        logView.text = GTRLogger.shared.contents()
        view.addSubview(logView)

        NSLayoutConstraint.activate([
            logView.leadingAnchor.constraint(equalTo: view.leadingAnchor, constant: 16),
            logView.trailingAnchor.constraint(equalTo: view.trailingAnchor, constant: -16),
            logView.topAnchor.constraint(equalTo: restoreButton.superview!.superview!.bottomAnchor, constant: 14),
            logView.bottomAnchor.constraint(equalTo: view.safeAreaLayoutGuide.bottomAnchor, constant: -12)
        ])
    }


    // MARK: - options

    private var selectedPMs: Set<String> {
        get { Set(UserDefaults.standard.stringArray(forKey: "gat0r.pms") ?? ["sileo"]) }
        set { UserDefaults.standard.set(Array(newValue), forKey: "gat0r.pms") }
    }

    private func buildOptions() {
        optionsCard.backgroundColor = Palette.swamp
        optionsCard.layer.cornerRadius = 18
        optionsCard.layer.borderWidth = 1
        optionsCard.layer.borderColor = Palette.scale.cgColor
        optionsCard.translatesAutoresizingMaskIntoConstraints = false

        let title = UILabel()
        title.text = "PACKAGE MANAGERS"
        title.font = UIFont(name: "HelveticaNeue-Bold", size: 11)
            ?? .systemFont(ofSize: 11, weight: .bold)
        title.textColor = Palette.mud

        let chips = UIStackView()
        chips.axis = .horizontal
        chips.spacing = 6
        chips.distribution = .fillEqually
        chips.translatesAutoresizingMaskIntoConstraints = false
        for name in pmNames {
            let b = UIButton(type: .system)
            b.setTitle(name, for: .normal)
            b.titleLabel?.font = UIFont(name: "HelveticaNeue-Bold", size: 12)
                ?? .systemFont(ofSize: 12, weight: .bold)
            b.layer.cornerRadius = 10
            b.layer.borderWidth = 1
            b.addTarget(self, action: #selector(togglePM(_:)), for: .touchUpInside)
            b.heightAnchor.constraint(equalToConstant: 34).isActive = true
            pmButtons.append(b)
            chips.addArrangedSubview(b)
        }

        let pwTitle = UILabel()
        pwTitle.text = "ROOT PASSWORD  (su)"
        pwTitle.font = title.font
        pwTitle.textColor = Palette.mud

        pwField.text = UserDefaults.standard.string(forKey: "gat0r.rootpw") ?? "alpine"
        pwField.placeholder = "alpine"
        pwField.isSecureTextEntry = true
        pwField.autocapitalizationType = .none
        pwField.autocorrectionType = .no
        pwField.textColor = Palette.tooth
        pwField.backgroundColor = Palette.deep
        pwField.layer.cornerRadius = 10
        pwField.layer.borderWidth = 1
        pwField.layer.borderColor = Palette.scale.cgColor
        pwField.leftView = UIView(frame: CGRect(x: 0, y: 0, width: 10, height: 1))
        pwField.leftViewMode = .always
        pwField.font = UIFont(name: "Menlo-Regular", size: 14) ?? .systemFont(ofSize: 14)
        pwField.heightAnchor.constraint(equalToConstant: 36).isActive = true
        pwField.addTarget(self, action: #selector(pwChanged), for: .editingChanged)

        for b in [tweaksButton, safeButton] {
            b.titleLabel?.font = UIFont(name: "HelveticaNeue-Bold", size: 12)
                ?? .systemFont(ofSize: 12, weight: .bold)
            b.layer.cornerRadius = 10
            b.layer.borderWidth = 1
            b.layer.borderColor = Palette.scale.cgColor
            b.setTitleColor(Palette.tooth, for: .normal)
            b.heightAnchor.constraint(equalToConstant: 34).isActive = true
        }
        tweaksButton.addTarget(self, action: #selector(toggleTweaks), for: .touchUpInside)
        safeButton.addTarget(self, action: #selector(toggleSafeMode), for: .touchUpInside)
        let tweakRow = UIStackView(arrangedSubviews: [tweaksButton, safeButton])
        tweakRow.axis = .horizontal
        tweakRow.spacing = 6
        tweakRow.distribution = .fillEqually

        let stack = UIStackView(arrangedSubviews: [title, chips, pwTitle, pwField, tweakRow])
        stack.axis = .vertical
        stack.spacing = 8
        stack.setCustomSpacing(12, after: chips)
        stack.setCustomSpacing(12, after: pwField)
        stack.translatesAutoresizingMaskIntoConstraints = false

        optionsCard.addSubview(stack)
        view.addSubview(optionsCard)

        NSLayoutConstraint.activate([
            optionsCard.topAnchor.constraint(equalTo: statusDetail.superview!.bottomAnchor, constant: 12),
            optionsCard.leadingAnchor.constraint(equalTo: view.leadingAnchor, constant: 16),
            optionsCard.trailingAnchor.constraint(equalTo: view.trailingAnchor, constant: -16),

            stack.topAnchor.constraint(equalTo: optionsCard.topAnchor, constant: 12),
            stack.leadingAnchor.constraint(equalTo: optionsCard.leadingAnchor, constant: 14),
            stack.trailingAnchor.constraint(equalTo: optionsCard.trailingAnchor, constant: -14),
            stack.bottomAnchor.constraint(equalTo: optionsCard.bottomAnchor, constant: -12)
        ])
        stylePMs()
        refreshTweakButtons()
    }

    private func refreshTweakButtons() {
        let st = gtr_tweak_state()
        let title: String
        if st == 0 { title = "NO ENTRY INJECTOR" }
        else if st == 2 { title = "LOAD TWEAKS: OFF" }
        else { title = "LOAD TWEAKS: ON" }
        tweaksButton.setTitle(title, for: .normal)
        tweaksButton.backgroundColor = st == 2 ? Palette.jaw.withAlphaComponent(0.25) : Palette.swamp
        safeButton.setTitle(gtr_safe_mode_active() ? "EXIT SAFE MODE" : "SAFE MODE", for: .normal)
        safeButton.backgroundColor = gtr_safe_mode_active() ? Palette.jaw.withAlphaComponent(0.25) : Palette.swamp
    }

    @objc private func toggleTweaks() {
        let want = gtr_tweak_state() != 2
        DispatchQueue.global(qos: .userInitiated).async {
            var buf = [CChar](repeating: 0, count: 1024)
            let ok = gtr_tweaks_apply(want, &buf, 1024)
            let text = String(cString: buf)
            DispatchQueue.main.async {
                GTRLogger.shared.log(text)
                self.refreshTweakButtons()
                if ok { gtr_tweaks_respring() }
            }
        }
    }

    @objc private func toggleSafeMode() {
        let exiting = gtr_safe_mode_active()
        DispatchQueue.global(qos: .userInitiated).async {
            var buf = [CChar](repeating: 0, count: 1024)
            let ok = exiting ? gtr_safe_mode_exit(&buf, 1024) : gtr_safe_mode_enter(&buf, 1024)
            let text = String(cString: buf)
            DispatchQueue.main.async {
                GTRLogger.shared.log(text)
                self.refreshTweakButtons()
                if ok { gtr_tweaks_respring() }
            }
        }
    }

    private func stylePMs() {
        let sel = selectedPMs
        for b in pmButtons {
            guard let name = b.title(for: .normal) else { continue }
            let on = sel.contains(name)
            b.backgroundColor = on ? Palette.moss : .clear
            b.setTitleColor(on ? Palette.deep : Palette.mud, for: .normal)
            b.layer.borderColor = (on ? Palette.moss : Palette.scale).cgColor
        }
    }

    @objc private func togglePM(_ sender: UIButton) {
        guard let name = sender.title(for: .normal) else { return }
        var sel = selectedPMs
        if sel.contains(name) { sel.remove(name) } else { sel.insert(name) }
        selectedPMs = sel
        stylePMs()
    }

    @objc private func pwChanged() {
        UserDefaults.standard.set(pwField.text ?? "", forKey: "gat0r.rootpw")
    }

    // MARK: - state

    private func refresh() {
        let jailed = JailbreakCoordinator.shared.isJailbroken

        if jailed {
            statusLabel.text = "JAILBROKEN"
            statusLabel.textColor = Palette.moss
            statusDetail.text = "The swamp is open. \(device.model) on iOS \(device.version). Restore returns the rootfs to stock."
            jawButton.isEnabled = false
            jawButton.alpha = 0.4
            jawButton.setTitle("JAWBITE COMPLETE", for: .normal)
            restoreButton.isEnabled = true
        } else {
            statusLabel.text = "NOT JAILBROKEN"
            statusLabel.textColor = Palette.jaw
            statusDetail.text = "\(device.model) · iOS \(device.version) · \(device.architecture). Bootstrap files go in Documents/bootstrap."
            jawButton.isEnabled = !busy
            jawButton.alpha = busy ? 0.5 : 1
            jawButton.setTitle(busy ? "BITING…" : "INITIATE JAWBITE", for: .normal)
            restoreButton.isEnabled = false
        }
        logView.text = GTRLogger.shared.contents()
        let tail = logView.text as NSString
        if tail.length > 0 {
            logView.scrollRangeToVisible(NSRange(location: tail.length - 1, length: 1))
        }
    }

    @objc private func bite() {
        guard !busy else { return }
        busy = true
        refresh()
        JailbreakCoordinator.shared.start { [weak self] ok, message in
            guard let self = self else { return }
            self.busy = false
            GTRLogger.shared.log(ok ? "jawbite complete" : "jawbite incomplete")
            GTRLogger.shared.log(message)
            self.refresh()
            if !ok { self.alert("Jawbite incomplete", message) }
        }
    }

    @objc private func restore() {
        guard !busy else { return }
        let sheet = UIAlertController(
            title: "Restore rootfs?",
            message: "Deletes exactly the files the bootstrap manifest lists and puts the original boot logo back. This cannot be undone.",
            preferredStyle: .alert)
        sheet.addAction(UIAlertAction(title: "Cancel", style: .cancel))
        sheet.addAction(UIAlertAction(title: "Restore", style: .destructive) { [weak self] _ in
            guard let self = self else { return }
            self.busy = true
            self.refresh()
            JailbreakCoordinator.shared.restoreRootfs { ok, detail in
                self.busy = false
                GTRLogger.shared.log(detail)
                self.refresh()
                if !ok { self.alert("Restore incomplete", detail) }
            }
        })
        present(sheet, animated: true)
    }

    @objc private func openDiagnostics() {
        navigationController?.pushViewController(DiagnosticsViewController(), animated: true)
    }

    private func alert(_ title: String, _ body: String) {
        let a = UIAlertController(title: title, message: body,
                                  preferredStyle: .alert)
        a.addAction(UIAlertAction(title: "OK", style: .default))
        present(a, animated: true)
    }
}
