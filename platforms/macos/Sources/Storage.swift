import CryptoKit
import Foundation
import Security

private let lock = NSLock()
private var cachedKey: SymmetricKey?

// Use the login keychain shared by the input method and its settings app.
// Keychain access denial must never be interpreted as a missing key.
private func storageKey(create: Bool) -> SymmetricKey? {
  lock.lock()
  defer { lock.unlock() }
  if let cachedKey { return cachedKey }
  let item: [String: Any] = [
    kSecClass as String: kSecClassGenericPassword,
    kSecAttrService as String: "Project Key Local Storage",
    kSecAttrAccount as String: "AES-GCM-v1",
    kSecAttrSynchronizable as String: false
  ]
  var query = item
  query[kSecReturnData as String] = true
  for _ in 0..<2 {
    var result: CFTypeRef?
    let status = SecItemCopyMatching(query as CFDictionary, &result)
    if status == errSecSuccess, let data = result as? Data, data.count == 32 {
      cachedKey = SymmetricKey(data: data)
      return cachedKey
    }
    guard status == errSecItemNotFound, create else { return nil }
    let key = SymmetricKey(size: .bits256)
    var add = item
    add[kSecValueData as String] = key.withUnsafeBytes { Data($0) }
    let saved = SecItemAdd(add as CFDictionary, nil)
    if saved == errSecDuplicateItem { continue }
    guard saved == errSecSuccess else { return nil }
    cachedKey = key
    return key
  }
  return nil
}

// Caller reserves input length plus 12 bytes of nonce and 16 bytes of tag.
@_cdecl("PKTransformStorage")
public func transformStorage(_ encrypt: Int32, _ bytes: UnsafePointer<UInt8>, _ count: Int,
                             _ output: UnsafeMutablePointer<UInt8>) -> Int {
  guard let key = storageKey(create: encrypt != 0) else { return -1 }
  do {
    let input = Data(bytes: bytes, count: count)
    let result: Data
    if encrypt != 0 {
      guard let combined = try AES.GCM.seal(input, using: key).combined else { return -1 }
      result = combined
    } else {
      result = try AES.GCM.open(AES.GCM.SealedBox(combined: input), using: key)
    }
    result.copyBytes(to: output, count: result.count)
    return result.count
  } catch { return -1 }
}
