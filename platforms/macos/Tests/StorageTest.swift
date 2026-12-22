// Linked only into StorageTest. Shadow Security calls so tests never touch a real keychain.
import Foundation
import Security

private var interaction = true
private var lookups = 0
private var response = errSecInteractionNotAllowed

func SecKeychainGetUserInteractionAllowed(_ value: UnsafeMutablePointer<DarwinBoolean>) -> OSStatus {
  value.pointee = DarwinBoolean(interaction)
  return errSecSuccess
}

func SecKeychainSetUserInteractionAllowed(_ allowed: Bool) -> OSStatus {
  interaction = allowed
  return errSecSuccess
}

func SecItemCopyMatching(_ query: CFDictionary, _ result: UnsafeMutablePointer<CFTypeRef?>) -> OSStatus {
  lookups += 1
  precondition(interaction == (lookups > 1))
  // Typing while a prompt is pending must not wait for the same lock.
  precondition(transform([1], true) == nil)
  if response == errSecSuccess { result.pointee = Data(repeating: 7, count: 32) as NSData }
  return response
}

func SecItemAdd(_ item: CFDictionary, _ result: UnsafeMutablePointer<CFTypeRef?>?) -> OSStatus {
  fatalError("Must not replace a denied or missing key for existing ciphertext")
}

private func transform(_ input: [UInt8], _ encrypt: Bool) -> [UInt8]? {
  var output = [UInt8](repeating: 0, count: input.count + 28)
  let count = transformStorage(encrypt ? 1 : 0, input, input.count, &output)
  return count < 0 ? nil : Array(output.prefix(count))
}

@main
struct StorageTest {
  static func main() {
    precondition(!prepareStorage(false, true))
    precondition(interaction && storageUnavailable())
    response = errSecUserCanceled
    precondition(!prepareStorage(true, true))
    for _ in 0..<8 {
      precondition(!prepareStorage(false, true))
      precondition(transform([1], false) == nil && transform([1], true) == nil)
    }
    precondition(lookups == 2)
    response = errSecItemNotFound
    precondition(!prepareStorage(true, false))
    response = errSecSuccess
    precondition(prepareStorage(true, false) && !storageUnavailable())
    let data: [UInt8] = [1, 2, 3]
    let sealed = transform(data, true)!
    precondition(transform(sealed, false) == data && lookups == 4)
    print("StorageTest passed")
  }
}
