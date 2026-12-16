import UIKit

@UIApplicationMain
class AppDelegate: UIResponder, UIApplicationDelegate {

    var window: UIWindow?

    /// Copies the bundled package-manager debs into Documents/bootstrap/debs
    /// on launch, so the post-exploit stage finds them offline.
    private func seedBundledDebs() {
        let fm = FileManager.default
        let docs = fm.urls(for: .documentDirectory, in: .userDomainMask)[0]
        let dir = docs.appendingPathComponent("bootstrap/debs", isDirectory: true)
        try? fm.createDirectory(at: dir, withIntermediateDirectories: true)
        guard let urls = Bundle.main.urls(forResourcesWithExtension: "deb",
                                          subdirectory: nil) else { return }
        for src in urls {
            let dst = dir.appendingPathComponent(src.lastPathComponent)
            if !fm.fileExists(atPath: dst.path) {
                try? fm.copyItem(at: src, to: dst)
            }
        }
    }

    func application(
        _ application: UIApplication,
        didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?
    ) -> Bool {

        seedBundledDebs()

        window = UIWindow(frame: UIScreen.main.bounds)

        let controller = ViewController()
        let navigation = UINavigationController(
            rootViewController: controller
        )

        navigation.isNavigationBarHidden = true
        window?.rootViewController = navigation
        window?.makeKeyAndVisible()

        return true
    }
}
